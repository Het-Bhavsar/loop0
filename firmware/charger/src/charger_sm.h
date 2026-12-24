/* LOOPØ slide-on charger pack: what it does, without any hardware. SPDX: see LICENSE.md of LOOPØ.
 * One step every 20 ms. The chip-specific part is main.c. */
#ifndef LOOP0_CHARGER_SM_H_
#define LOOP0_CHARGER_SM_H_
#include <stdbool.h>
#include <stdint.h>

/* Times in ms, voltages in mV. The level steps are ordinary Li-ion values, not measured on the 602040 cell. */
#define CH_STEP_MS 20u
#define CH_DEBOUNCE_MS 60u
#define CH_SLIDE_MS 300u         /* the band must sit this long before power starts */
#define CH_SHOW_MS 5000u         /* level lights after a press or when the band slides on */
#define CH_BOOT_MS 5000u         /* IP6829 blinks both lights 3 times at power-up (datasheet 11.7, p. 11). Length not given: measure */
#define CH_ANSWER_MS 20000u      /* the band must have answered by then */
#define CH_FULL_MS 3000u         /* full = the error light of the IP6829 steadily on */
#define CH_BLINK_WINDOW_MS 4000u /* fault = it changes at least 3 times in this window */
#define CH_BLINK_EDGES 3u
#define CH_FAULT_RETRY_MS 60000u
#define CH_FAULT_TRIES 3u
#define CH_TOPUP_MS 7200000u     /* band still on after full: look again every 2 hours */
#define CH_SEND_MAX_MS 14400000u /* never longer than 4 hours in one go */
#define CH_LOW_MS 2000u
#define CH_EMPTY_MV 3200u        /* stop sending below this, under load */
#define CH_RESTART_MV 3500u      /* and do not start again below this */
#define CH_LOAD_MV 60u           /* the cell sags about this much while sending [measure] */

enum ch_state { CH_IDLE, CH_SEND, CH_FULL, CH_FAULT, CH_GIVE_UP, CH_EMPTY };

struct ch_in {
	uint32_t now_ms;
	uint16_t cell_mv;
	bool band;      /* slide switch closed: the pack sits on the band */
	bool button;
	bool usb;
	bool usb_chg;   /* TP4056 says charging */
	bool usb_full;  /* TP4056 says full */
	bool tx_on;     /* IP6829 LED1: steady while the band charges */
	bool tx_err;    /* IP6829 LED2: steady = full, blinking = fault (datasheet 11.7) */
};
struct ch_out {
	bool boost;       /* 5 V for the transmitter */
	uint8_t lights;   /* bit 0..3 = level lights */
	bool sleep_ok;    /* nothing to do until a pin changes */
};
struct ch_deb { bool level; bool raw; uint32_t since; };
struct ch_sm {
	enum ch_state st;
	uint32_t since, show_until, low_since, err_since, win_start;
	uint8_t edges, tries;
	bool answered, err_last, low, show, button_used;
	uint8_t lvl;
	struct ch_deb band, button;
};

void ch_init(struct ch_sm *s, uint32_t now_ms);
void ch_step(struct ch_sm *s, const struct ch_in *in, struct ch_out *out);
uint8_t ch_level(uint16_t cell_mv, bool sending, uint8_t last); /* 0..4 lights */
#endif
