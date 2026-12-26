#include <stdio.h>
#include <string.h>
#include "charger_sm.h"
#include "link_table.h"
#include "link_sim.h"
static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
static struct ch_sm s; static struct ch_in in; static struct ch_out o;
/* the world: which gap, what the band draws, what a piece of metal takes, is there a band, does the chip answer */
static int gap; static double load, metal; static bool there, chip; static uint32_t on_at; static double mv;
static double at(const uint16_t t[3][4][6], int d)
{
	int k = 0;

	while (k < 4 && load > LOAD_MA[k + 1]) k++;
	double f = (load - LOAD_MA[k]) / (LOAD_MA[k + 1] - LOAD_MA[k]);

	f = f < 0 ? 0 : f; /* f > 1: beyond the last simulated load, straight on */
	return t[gap][d][k] + f * ((double)t[gap][d][k + 1] - t[gap][d][k]);
}
static void reset(uint32_t t0) { memset(&in, 0, sizeof in); memset(&o, 0, sizeof o); in.now_ms = t0; in.cell_mv = 3900; gap = 0; load = 8; metal = 0; there = chip = true; ch_init(&s, t0); }
static void run(uint32_t ms)
{
	for (uint32_t i = 0; i < ms; i += CH_STEP_MS) {
		bool was = o.boost;

		in.now_ms += CH_STEP_MS;
		in.tx_ready = o.boost && chip && in.now_ms - on_at > 200;
		in.tx_ma10 = in.tx_amp = 0; in.tx_limit = false; mv = 0;
		if (o.rf) {
			double v = 3.6 + LK_REG[o.drive] * .1, m = there ? at(LINK_MA10, o.drive) : ALONE_MA10[o.drive];

			m += metal * v / 5.1 * v / 5.1 / v * 10; /* metal: this many mW at 5.1 V */
			in.tx_ma10 = (uint16_t)m; in.tx_amp = (uint8_t)(there ? at(LINK_AMP, o.drive) : ALONE_AMP[o.drive]); in.tx_limit = m >= 3500; mv = there ? at(LINK_MV, o.drive) : 0;
		}
		ch_step(&s, &in, &o);
		if (o.boost && !was) on_at = in.now_ms;
		if (o.rf && !in.band) { fails++; printf("FAIL field without a band\n"); return; }
	}
}
static void slide(void) { in.band = true; run(400); }
int main(void)
{
	const uint32_t T0[2] = {1000u, 0xFFFFF000u}; /* also across the wrap of the clock */
	for (int k = 0; k < 2; k++) {
		reset(T0[k]); run(1000); CHECK(!o.boost && !o.lights && o.sleep_ok);
		in.band = true; run(200); CHECK(!o.boost); run(200); CHECK(o.boost && !o.rf); CHECK(o.lights == 0x7);
		run(400); CHECK(o.rf && o.drive == 0); while (in.now_ms - s.rf_since < CH_RUN_MS && o.rf) { CHECK(o.drive == 0); run(CH_STEP_MS); } CHECK(o.rf && s.st == CH_SEND);   /* the look for metal, at the lowest drive */
		load = 70; run(6000); CHECK(o.link && !o.err && o.lights == 0 && !o.sleep_ok); CHECK(mv > 4700);
		in.band = false; run(CH_STEP_MS); CHECK(!o.boost && !o.rf && !o.link); run(6000); CHECK(o.sleep_ok);  /* off at once */
	}
	/* a bounce while sliding on */
	reset(0); for (int i = 0; i < 20; i++) { in.band = i & 1; run(40); CHECK(!o.boost); }
	/* a whole charge at every simulated gap: no false fault, enough voltage at every load, full at the end, off, again after two hours */
	for (gap = 0; gap < 3; gap++) {
		int g = gap; reset(0); gap = g; slide(); run(3000); CHECK(s.st == CH_SEND);
		for (load = 10; load <= 70; load += 5) { run(4000); CHECK(o.rf); CHECK(mv > 4700 && mv < 8000); }
		run(600000); CHECK(o.link); for (load = 100; load > 8; load -= 4) { run(20000); CHECK(o.rf); CHECK(mv > 4650 && mv < 8000); }
		load = 6; uint32_t t = 0; while (o.boost && t < CH_FULL_MS + 3000) { run(CH_STEP_MS); t += CH_STEP_MS; } CHECK(s.st == CH_FULL && !o.boost && o.err && t > CH_FULL_MS - 100000); run(CH_SHOW_END_MS + 100); CHECK(!o.err && o.sleep_ok);
		run(CH_TOPUP_MS - 20000); CHECK(!o.boost); run(20000); CHECK(o.boost);
	}
	/* a band that takes its full current at once looks like metal: its firmware must wait 3 s. Known limit, see README.md */
	reset(0); load = 70; slide(); run(2500); CHECK(s.st == CH_FAULT && s.why == CH_METAL);
	/* a cycling load must not make the drive hunt */
	reset(0); slide(); run(3000); load = 70; run(10000); int changes = 0; uint8_t last = o.drive;
	for (int i = 0; i < 600; i++) { load = i & 1 ? 73 : 67; run(500); changes += o.drive != last; last = o.drive; } CHECK(changes <= 1);
	/* no band on the coil although the switch is closed */
	reset(0); there = false; slide(); run(700); CHECK(!o.boost && s.st == CH_FAULT && s.why == CH_NO_BAND);
	reset(0); slide(); run(3000); load = 70; run(5000); there = false; run(300); CHECK(!o.boost && s.why == CH_NO_BAND);
	/* metal: found at the start if it takes enough. What is NOT found is printed, it is a limit of this method */
	for (gap = 0; gap < 3; gap++) {
		int g = gap, least = 0;
		for (int m = 0; m <= 1500; m += 10) { reset(0); gap = g; metal = m; slide(); run(2500); bool f = s.st == CH_FAULT && (s.why == CH_METAL || s.why == CH_OVERLOAD); if (f && !least) least = m; if (least) CHECK(f); }
		CHECK(least > 0 && least < 500); printf("metal at the start, gap %d: found from %d mW at 5.1 V drive\n", g, least);
	}
	reset(0); slide(); run(3000); load = 100; run(5000); metal = 1500; run(200); CHECK(!o.boost && s.why == CH_OVERLOAD);
	/* silent chip, also in the middle of it */
	reset(0); chip = false; slide(); run(700); CHECK(!o.boost && s.why == CH_NO_CHIP);
	reset(0); slide(); run(3000); chip = false; run(40); CHECK(!o.boost && s.why == CH_NO_CHIP);
	/* three tries a minute apart, then it gives up until pressed */
	reset(0); chip = false; slide(); run(700); CHECK(s.st == CH_FAULT && s.tries == 1); run(CH_FAULT_RETRY_MS + 600); CHECK(s.st == CH_FAULT && s.tries == 2); run(CH_FAULT_RETRY_MS + 600); CHECK(s.st == CH_GIVE_UP);
	int bl = 0; for (int i = 0; i < 100; i++) { run(20); bl += o.err; } CHECK(bl > 30 && bl < 70); run(20000); CHECK(o.sleep_ok && !o.err); run(3 * CH_FAULT_RETRY_MS); CHECK(!o.boost);
	chip = true; in.button = true; run(200); in.button = false; run(600); CHECK(o.rf && s.tries == 0);
	/* empty cell: stops, does not swing back up by itself, starts again when USB has filled it a little */
	reset(0); slide(); run(10000); in.cell_mv = 3150; run(1000); CHECK(o.boost); in.cell_mv = 3300; run(100); in.cell_mv = 3150; run(1500); CHECK(o.boost); run(800); CHECK(!o.boost && s.st == CH_EMPTY);
	in.cell_mv = 3520; run(60000); CHECK(!o.boost && o.sleep_ok); in.usb = in.usb_chg = true; run(100); CHECK(!o.boost); in.cell_mv = 3650; run(100); CHECK(o.boost);
	reset(0); in.cell_mv = 3400; in.band = true; run(1000); CHECK(!o.boost && s.st == CH_EMPTY);
	/* never longer than four hours */
	reset(0); slide(); run(2500); load = 70; run(CH_SEND_MAX_MS - 4000); CHECK(o.boost); run(4000); CHECK(!o.boost);
	/* level lights */
	CHECK(ch_level(3400, false, 0) == 0 && ch_level(3500, false, 0) == 1 && ch_level(3700, false, 0) == 2 && ch_level(3850, false, 0) == 3 && ch_level(4000, false, 0) == 4);
	CHECK(ch_level(3990, false, 4) == 4 && ch_level(3970, false, 4) == 3 && ch_level(3950, true, 0) == 4);
	reset(0); in.button = true; run(200); in.button = false; CHECK(o.lights == 0x7 && !o.sleep_ok); run(6000); CHECK(o.lights == 0 && o.sleep_ok);
	reset(0); in.usb = in.usb_chg = true; int a = 0, b = 0, x = 0; for (int i = 0; i < 100; i++) { run(20); a += o.lights == 0x7; b += o.lights == 0xF; } CHECK(a > 40 && b > 40 && a + b == 100);
	in.usb_chg = false; in.usb_full = true; run(20); CHECK(o.lights == 0xF); in.usb_full = false; for (int i = 0; i < 100; i++) { run(20); x += o.lights == 0x9; } CHECK(x > 40 && x < 60);
	/* whatever happens, no field without the band and never above the lowest drive before the look for metal is over */
	reset(0); uint32_t r = 1, rf_at = 0; bool was = false; for (long i = 0; i < 2000000; i++) {
		r = r * 1103515245u + 12345u; uint32_t q = r >> 16;
		if (q % 50 == 0) in.band = !in.band; if (q % 70 == 1) in.button = !in.button; if (q % 300 == 2) in.usb = !in.usb; if (q % 400 == 3) chip = !chip; if (q % 200 == 4) there = !there;
		if (q % 90 == 5) load = q % 101; if (q % 500 == 6) gap = q % 3; if (q % 700 == 7) metal = q % 900; if (q % 900 == 8) in.cell_mv = (uint16_t)(3000 + q % 1200);
		in.usb_chg = q & 64; in.usb_full = q & 128; run(20);
		if (o.rf && !was) rf_at = in.now_ms; was = o.rf;
		if ((o.rf && !in.band) || (o.rf && !o.boost) || o.drive >= LK_DRIVES || (o.rf && o.drive && in.now_ms - rf_at < CH_RUN_MS) || (o.sleep_ok && o.boost)) { fails++; printf("FAIL at random step %ld\n", i); break; }
	}
	/* the least a band charges with (24 mA when warm, drivers/bq21061.h) must not look like a full one, at every gap */
	for (int g = 0; g < 3; g++) { reset(0); gap = g; load = 10; slide(); run(3500); load = 23.75; run(3600000); CHECK(o.rf && s.st == CH_SEND); load = 2; run(CH_FULL_MS + 5000); CHECK(!o.boost && s.st == CH_FULL); }
	checks++; printf("%d checks, %d failed\n", checks, fails); return fails != 0;
}
