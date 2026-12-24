#include "charger_sm.h"

static bool past(uint32_t now, uint32_t from, uint32_t ms) { return (uint32_t)(now - from) >= ms; }

/* A pin counts as changed once it held still for `ms`; letting go of the band counts sooner than sliding on. */
static bool debounce(struct ch_deb *d, bool raw, uint32_t now, uint32_t on_ms, uint32_t off_ms)
{
	if (raw != d->raw) {
		d->raw = raw;
		d->since = now;
	}
	if (d->raw != d->level && past(now, d->since, d->raw ? on_ms : off_ms)) {
		d->level = d->raw;
		return true;
	}
	return false;
}

uint8_t ch_level(uint16_t mv, bool sending, uint8_t last)
{
	static const uint16_t step[4] = {3500, 3700, 3850, 4000};
	uint16_t v = (uint16_t)(mv + (sending ? CH_LOAD_MV : 0));
	uint8_t n = 0;

	for (uint8_t i = 0; i < 4; i++) {
		/* 20 mV of play, so a light at the edge does not flicker */
		if (v >= (uint16_t)(step[i] - (last > i ? 20 : 0))) {
			n = (uint8_t)(i + 1);
		}
	}
	return n;
}

static void go(struct ch_sm *s, enum ch_state st, uint32_t now)
{
	s->st = st;
	s->since = now;
	s->answered = false;
	s->low = false;
	s->err_last = false;
	s->edges = 0;
	s->win_start = now;
	s->err_since = now;
}

void ch_init(struct ch_sm *s, uint32_t now)
{
	*s = (struct ch_sm){0};
	go(s, CH_IDLE, now);
}

static void start(struct ch_sm *s, const struct ch_in *in)
{
	go(s, in->cell_mv >= CH_RESTART_MV ? CH_SEND : CH_EMPTY, in->now_ms);
}

static void send_step(struct ch_sm *s, const struct ch_in *in)
{
	uint32_t now = in->now_ms;

	if (in->cell_mv >= CH_EMPTY_MV) {
		s->low = false;
	} else if (!s->low) {
		s->low = true;
		s->low_since = now;
	} else if (past(now, s->low_since, CH_LOW_MS)) {
		go(s, CH_EMPTY, now);
		return;
	}
	if (!past(now, s->since, CH_BOOT_MS)) {
		s->win_start = now; /* both lights blink three times at power-up: that means nothing */
		s->err_last = in->tx_err;
		s->err_since = now;
		return;
	}
	if (in->tx_on) {
		s->answered = true;
	}
	if (past(now, s->win_start, CH_BLINK_WINDOW_MS)) {
		s->win_start = now;
		s->edges = 0;
	}
	if (in->tx_err != s->err_last) {
		s->err_last = in->tx_err;
		s->err_since = now;
		s->edges++;
	}
	if (in->tx_err && past(now, s->err_since, CH_FULL_MS)) {
		go(s, CH_FULL, now);
		s->tries = 0;
		return;
	}
	if (s->edges >= CH_BLINK_EDGES || (!s->answered && past(now, s->since, CH_ANSWER_MS))) {
		s->tries++;
		go(s, s->tries >= CH_FAULT_TRIES ? CH_GIVE_UP : CH_FAULT, now);
		return;
	}
	if (past(now, s->since, CH_SEND_MAX_MS)) {
		go(s, CH_FULL, now);
	}
}

static uint8_t lights(struct ch_sm *s, const struct ch_in *in)
{
	uint32_t now = in->now_ms;
	bool half = (now / 500u) & 1u, fast = (now / 125u) & 1u;
	uint8_t n = s->lvl = ch_level(in->cell_mv, s->st == CH_SEND, s->lvl);
	uint8_t bar = (uint8_t)((1u << n) - 1u);

	if (s->show && (int32_t)(now - s->show_until) >= 0) {
		s->show = false;
	}
	if (s->st == CH_GIVE_UP && !past(now, s->since, 10000u)) {
		return fast ? 0x6 : 0; /* the two middle lights: wireless fault */
	}
	if (s->st == CH_EMPTY && !past(now, s->since, 3000u)) {
		return fast ? 0x1 : 0; /* first light: pack is empty */
	}
	if (in->usb) {
		if (in->usb_full) {
			return 0xF;
		}
		if (!in->usb_chg) {
			return half ? 0x9 : 0; /* the two outer lights: charging paused, too hot or too cold */
		}
		return half && n < 4 ? (uint8_t)(bar | 1u << n) : bar;
	}
	if (s->show) {
		return n ? bar : (uint8_t)(half ? 1 : 0);
	}
	return 0;
}

void ch_step(struct ch_sm *s, const struct ch_in *in, struct ch_out *out)
{
	uint32_t now = in->now_ms;
	bool slid = debounce(&s->band, in->band, now, CH_SLIDE_MS, CH_DEBOUNCE_MS) && s->band.level;
	bool pressed = debounce(&s->button, in->button, now, CH_DEBOUNCE_MS, CH_DEBOUNCE_MS) && s->button.level;

	if (slid || pressed) {
		s->show = true;
		s->show_until = now + CH_SHOW_MS;
	}
	if (!s->band.level || !in->band) {
		/* off the band: power stops in this very step, before the switch has settled */
		if (s->st != CH_IDLE) {
			go(s, CH_IDLE, now);
		}
		s->tries = 0;
		if (!in->band) {
			slid = false;
		}
	}
	if (slid) {
		start(s, in);
	} else if (s->band.level && in->band) {
		switch (s->st) {
		case CH_IDLE:
			start(s, in);
			break;
		case CH_SEND:
			send_step(s, in);
			break;
		case CH_FULL:
			if (past(now, s->since, CH_TOPUP_MS)) {
				start(s, in);
			}
			break;
		case CH_FAULT:
			if (past(now, s->since, CH_FAULT_RETRY_MS)) {
				start(s, in);
			}
			break;
		case CH_GIVE_UP:
			if (pressed) {
				s->tries = 0;
				start(s, in);
			}
			break;
		case CH_EMPTY:
			if (in->cell_mv >= CH_RESTART_MV + (in->usb ? 100u : 0u) && (in->usb || pressed)) {
				start(s, in);
			}
			break;
		}
	}
	out->boost = s->st == CH_SEND;
	out->lights = lights(s, in);
	out->sleep_ok = s->st != CH_SEND && !s->show && !in->usb && !in->button && !out->lights &&
			s->band.level == in->band && s->button.level == in->button &&
			!((s->st == CH_GIVE_UP && !past(now, s->since, 10000u)) || (s->st == CH_EMPTY && !past(now, s->since, 3000u)));
}
