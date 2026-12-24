#include <stdio.h>
#include <string.h>
#include "charger_sm.h"
static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static struct ch_sm s; static struct ch_in in; static struct ch_out o;
static int err_mode; /* 0 dark, 1 steady, 2 blinking */
static int boot_blink = 1; static uint32_t boost_at; static bool was;
static void reset(uint32_t t0) { memset(&in, 0, sizeof in); in.now_ms = t0; in.cell_mv = 3900; err_mode = 0; was = false; ch_init(&s, t0); memset(&o, 0, sizeof o); }
static bool tx; /* what LED1 shows once the band answers */
static void run(uint32_t ms) {
	for (uint32_t i = 0; i < ms; i += CH_STEP_MS) {
		in.now_ms += CH_STEP_MS;
		uint32_t up = in.now_ms - boost_at; bool b = (in.now_ms / 300u) & 1u;
		if (!o.boost) { in.tx_on = in.tx_err = false; }
		else if (boot_blink && up < 1800) { in.tx_on = in.tx_err = b; }
		else { in.tx_on = tx; in.tx_err = err_mode == 1 || (err_mode == 2 && b); }
		ch_step(&s, &in, &o);
		if (o.boost && !was) boost_at = in.now_ms;
		was = o.boost;
	}
}
int main(void) {
	const uint32_t T0[2] = {1000u, 0xFFFFF000u}; /* also across the wrap of the clock */
	for (int k = 0; k < 2; k++) {
		reset(T0[k]); tx = true; run(1000); CHECK(!o.boost && o.lights == 0 && o.sleep_ok);
		in.band = true; run(200); CHECK(!o.boost); run(200); CHECK(o.boost && s.st == CH_SEND);      /* slides on, starts */
		CHECK(o.lights == 0x7); run(5200); CHECK(o.lights == 0); CHECK(!o.sleep_ok);                  /* 3 lights, then dark */
		run(600000); CHECK(s.st == CH_SEND);                                                         /* the power-up blinks were not a fault */
		in.band = false; run(CH_STEP_MS); CHECK(!o.boost);                                           /* off at once */
		run(6000); CHECK(o.sleep_ok);
	}
	/* a bounce while sliding on */
	reset(0); for (int i = 0; i < 20; i++) { in.band = i & 1; run(40); CHECK(!o.boost); }
	/* full, stays off, looks again after two hours */
	reset(0); in.band = true; tx = true; run(20000); CHECK(o.boost); tx = false; err_mode = 1; run(3200); CHECK(!o.boost && s.st == CH_FULL); err_mode = 0; run(CH_TOPUP_MS - 5000); CHECK(!o.boost); tx = true; run(6000); CHECK(o.boost);
	/* a band that is already full answers with the steady light only */
	reset(0); in.band = true; tx = false; err_mode = 1; run(9000); CHECK(s.st == CH_FULL);
	/* fault: blinking light. Three tries, then it gives up until pressed */
	reset(0); in.band = true; tx = false; err_mode = 2; run(8000); CHECK(!o.boost && s.st == CH_FAULT && s.tries == 1); run(CH_FAULT_RETRY_MS); CHECK(o.boost); run(8000); CHECK(s.st == CH_FAULT && s.tries == 2); run(CH_FAULT_RETRY_MS + 8000); CHECK(s.st == CH_GIVE_UP && !o.boost);
	run(20000); CHECK(o.sleep_ok); run(3 * CH_FAULT_RETRY_MS); CHECK(!o.boost); err_mode = 0; tx = true; in.button = true; run(200); in.button = false; run(200); CHECK(o.boost && s.tries == 0);
	/* metal or nothing on the coil: no answer */
	reset(0); in.band = true; tx = false; run(CH_ANSWER_MS + 1000); CHECK(!o.boost && s.st == CH_FAULT);
	/* empty cell: stops, does not swing back up by itself, starts again when USB has filled it a little */
	reset(0); in.band = true; tx = true; run(10000); in.cell_mv = 3150; run(1000); CHECK(o.boost); in.cell_mv = 3300; run(100); in.cell_mv = 3150; run(1500); CHECK(o.boost); run(800); CHECK(!o.boost && s.st == CH_EMPTY);
	in.cell_mv = 3520; run(60000); CHECK(!o.boost && o.sleep_ok); in.usb = in.usb_chg = true; run(100); CHECK(!o.boost); in.cell_mv = 3650; run(100); CHECK(o.boost);
	reset(0); in.cell_mv = 3400; in.band = true; run(1000); CHECK(!o.boost && s.st == CH_EMPTY);
	/* never longer than four hours */
	reset(0); in.band = true; tx = true; run(CH_SEND_MAX_MS - 2000); CHECK(o.boost); run(4000); CHECK(!o.boost);
	/* level lights */
	CHECK(ch_level(3400, false, 0) == 0 && ch_level(3500, false, 0) == 1 && ch_level(3700, false, 0) == 2 && ch_level(3850, false, 0) == 3 && ch_level(4000, false, 0) == 4);
	CHECK(ch_level(3990, false, 4) == 4 && ch_level(3970, false, 4) == 3 && ch_level(3950, true, 0) == 4);
	reset(0); in.button = true; run(200); in.button = false; CHECK(o.lights == 0x7 && !o.sleep_ok); run(6000); CHECK(o.lights == 0 && o.sleep_ok);
	/* on USB: next light blinks, all four when full, outer two when the cell is too hot or too cold */
	reset(0); in.usb = in.usb_chg = true; int a = 0, b = 0, x = 0; for (int i = 0; i < 100; i++) { run(20); a += o.lights == 0x7; b += o.lights == 0xF; } CHECK(a > 40 && b > 40 && a + b == 100); in.usb_chg = false; in.usb_full = true; run(20); CHECK(o.lights == 0xF && !o.boost); in.usb_full = false; for (int i = 0; i < 100; i++) { run(20); x += o.lights == 0x9; } CHECK(x > 40);
	/* whatever the pins do, power never runs without the band */
	reset(0); uint32_t r = 1; for (long i = 0; i < 2000000; i++) { r = r * 1103515245u + 12345u; uint32_t q = r >> 16; if (q % 50 == 0) in.band = !in.band; if (q % 70 == 1) in.button = !in.button; if (q % 300 == 2) in.usb = !in.usb; in.usb_chg = q & 64; in.usb_full = q & 128; in.tx_on = q & 256; in.tx_err = q & 512; if (q % 100 == 3) in.cell_mv = (uint16_t)(3000 + r % 1300); in.now_ms += CH_STEP_MS; ch_step(&s, &in, &o); if (o.boost && !in.band) { CHECK(!"power without the band"); break; } if (o.sleep_ok && o.boost) { CHECK(!"asleep while sending"); break; } if (o.lights > 15) { CHECK(!"lights"); break; } }
	printf("%d checks, %d failed\n", checks, fails); return fails != 0;
}
