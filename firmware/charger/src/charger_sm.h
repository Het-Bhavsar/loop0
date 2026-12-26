/* LOOPØ slide-on charger pack, 13.56 MHz: what it does, without any hardware. SPDX: see LICENSE.md of LOOPØ.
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
#define CH_READY_MS 500u         /* the transmitter must have answered by then */
#define CH_SETTLE_MS 100u        /* after every change of the drive nothing is judged */
#define CH_CHECK_MS 1000u        /* from here ... */
#define CH_RUN_MS 2000u          /* ... to here, at the lowest drive, the band may not draw charging current: more is lost in metal */
#define CH_BAD_MS 40u            /* a reading out of range must last two steps */
#define CH_METAL_MS 100u
#define CH_UP_MS 300u
#define CH_DOWN_MS 2000u
#define CH_FULL_MS 300000u       /* full = 5 minutes of nothing but the band's own small current */
#define CH_SHOW_END_MS 10000u    /* how long "full" or "fault" shows */
#define CH_FAULT_RETRY_MS 60000u
#define CH_FAULT_TRIES 3u
#define CH_TOPUP_MS 7200000u     /* band still on after full: look again every 2 hours */
#define CH_SEND_MAX_MS 14400000u /* never longer than 4 hours in one go */
#define CH_LOW_MS 2000u
#define CH_EMPTY_MV 3200u        /* stop sending below this, under load */
#define CH_RESTART_MV 3500u      /* and do not start again below this */
#define CH_LOAD_MV 60u           /* the cell sags about this much while sending [measure] */

enum ch_state { CH_IDLE, CH_SEND, CH_FULL, CH_FAULT, CH_GIVE_UP, CH_EMPTY };
enum ch_why { CH_OK, CH_NO_CHIP, CH_NO_BAND, CH_METAL, CH_OVERLOAD };

struct ch_in {
	uint32_t now_ms;
	uint16_t cell_mv;
	bool band;      /* slide switch closed: the pack sits on the band */
	bool button;
	bool usb;
	bool usb_chg;   /* TP4056 says charging */
	bool usb_full;  /* TP4056 says full */
	bool tx_ready;  /* the transmitter answers, its clock runs and the zero of the current reading is taken */
	bool tx_limit;  /* its regulator limits the current (DS13541 table 91, i_lim) */
	uint16_t tx_ma10; /* current of the driver, 0.1 mA */
	uint8_t tx_amp; /* coil signal, steps of 13.02 mVpp on RFI */
};
struct ch_out {
	bool boost;       /* 5 V for the transmitter */
	bool rf;          /* field on */
	uint8_t drive;    /* 0..3, see link_table.h */
	bool link, err;   /* D5: the band charges. D6: steady = full, blinking = fault */
	uint8_t lights;   /* bit 0..3 = level lights */
	bool sleep_ok;    /* nothing to do until a pin changes */
};
struct ch_deb { bool level; bool raw; uint32_t since; };
struct ch_sm {
	enum ch_state st;
	uint32_t since, show_until, low_since, rf_since, set_since;
	uint32_t t_bad, t_alone, t_metal, t_up, t_down, t_idle;
	enum ch_why why;
	uint8_t tries, drive;
	bool rf, low, show, busy;
	uint16_t first; /* current at the lowest drive, before the band charges in earnest: it tells the gap */
	uint8_t lvl;
	struct ch_deb band, button;
};

void ch_init(struct ch_sm *s, uint32_t now_ms);
void ch_step(struct ch_sm *s, const struct ch_in *in, struct ch_out *out);
uint8_t ch_level(uint16_t cell_mv, bool sending, uint8_t last); /* 0..4 lights */
#endif
