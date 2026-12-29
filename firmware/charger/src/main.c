/* LOOPØ slide-on charger pack for 13.56 MHz, CH32V003F4U6 (U4) and ST25R3916B (U1). The hardware around charger_sm.c.
 * The logic runs every 20 ms while anything is going on; otherwise the chip sleeps and a pin wakes it.
 * The watchdog (100 ms awake, 8.2 s asleep) resets a hung chip; at reset BOOST_EN floats and R8 pulls it low, so the transmitter stops.
 * After such a reset the pack waits a minute before it sends again.
 * Pin 1 drives a light: program the option "NRST as GPIO" (minichlink -D).
 * Register names and pages: ST DS13541 Rev 11.
 * NOT RUN ON HARDWARE YET. */
#include "ch32fun.h"
#include "charger_sm.h"
#include "link_table.h"

#define PIN_FULL_N PC0
#define PIN_CHG_N PD0
#define PIN_SDA PC1
#define PIN_SCL PC2
#define PIN_BOOST PC3
#define PIN_BAND_N PC4
#define PIN_USB PC5
#define PIN_BTN_N PD2
#define PIN_LINK PC7
#define PIN_ERR PD7
/* the amplifier: PA2 = plus, PA1 = minus, PD4 = output and ADC channel 7 */
static const uint8_t LIGHT[4] = {PD6, PD5, PD3, PC6}; /* LV1..LV4 */

#define TICKS_PER_MS (FUNCONF_SYSTEM_CORE_CLOCK / 8000)
#define AWU_STEP_MS 480u /* 61440 / 128 kHz */
#define AWU_MAX 15u      /* 7.2 s, under the 8.2 s watchdog */

static void wdt_set(uint8_t pr, uint16_t rl)
{
	IWDG->CTLR = IWDG_WriteAccess_Enable;
	while (IWDG->STATR & (IWDG_PVU | IWDG_RVU)) {
	}
	IWDG->PSCR = pr;
	IWDG->RLDR = rl;
	while (IWDG->STATR & (IWDG_PVU | IWDG_RVU)) {
	}
	IWDG->CTLR = CTLR_KEY_Reload;
}
static void wdt_run(void) { wdt_set(0, 3199); }   /* 100 ms */
static void wdt_sleep(void) { wdt_set(6, 4095); } /* 8.19 s */

static void adc_init(void)
{
	/* HCLK / 4 = 6 MHz, the datasheet's limit below 3.2 V. The cell feeds the chip directly, so the
	 * built-in reference read against the supply gives the cell voltage. */
	RCC->CFGR0 = (RCC->CFGR0 & ~(0x1Fu << 11)) | (1u << 14);
	RCC->APB2PCENR |= RCC_APB2Periph_ADC1;
	RCC->APB2PRSTR |= RCC_APB2Periph_ADC1;
	RCC->APB2PRSTR &= ~RCC_APB2Periph_ADC1;
	ADC1->RSQR1 = ADC1->RSQR2 = 0;
	ADC1->RSQR3 = 8;
	ADC1->SAMPTR2 = 0x3FFFFFFF;
	ADC1->CTLR2 |= ADC_ADON | ADC_EXTSEL;
	ADC1->CTLR2 |= ADC_RSTCAL;
	while (ADC1->CTLR2 & ADC_RSTCAL) {
	}
	ADC1->CTLR2 |= ADC_CAL;
	while (ADC1->CTLR2 & ADC_CAL) {
	}
}
static uint32_t adc_sum(uint8_t ch, int n)
{
	uint32_t s = 0;

	ADC1->RSQR3 = ch;
	for (int i = -1; i < n; i++) { /* the first one after a change of channel is thrown away */
		ADC1->CTLR2 |= ADC_SWSTART;
		while (!(ADC1->STATR & ADC_EOC)) {
		}
		uint32_t v = ADC1->RDATAR;

		s += i < 0 ? 0 : v;
	}
	return s;
}
static uint16_t cell_mv(void)
{
	uint32_t s = adc_sum(8, 16);

	return s ? (uint16_t)(1200u * 1023u * 16u / s) : 0; /* 1.2 V reference */
}
/* output of the amplifier in 0.1 mV */
static uint32_t shunt_out(uint16_t vdd_mv) { return adc_sum(7, 32) * vdd_mv / 1023u * 10u / 32u; }

/* ---- I2C by hand, about 100 kHz. Both lines only ever pull down; R25 and R26 pull up to 5.3 V, which these two pins stand
 * (datasheet table 3-2: 5 V tolerant). They are left alone while the 5 V supply is off. */
static void pin_low(int p) { funDigitalWrite(p, 0); }
static void pin_free(int p) { funDigitalWrite(p, 1); }
static void i2c_wait(void) { Delay_Us(4); }
static bool i2c_byte(uint8_t b)
{
	for (int i = 0; i < 8; i++, b = (uint8_t)(b << 1)) {
		(b & 0x80 ? pin_free : pin_low)(PIN_SDA);
		i2c_wait();
		pin_free(PIN_SCL);
		i2c_wait();
		pin_low(PIN_SCL);
	}
	pin_free(PIN_SDA);
	i2c_wait();
	pin_free(PIN_SCL);
	i2c_wait();
	bool ok = !funDigitalRead(PIN_SDA);

	pin_low(PIN_SCL);
	return ok;
}
static void i2c_start(void)
{
	pin_free(PIN_SDA);
	pin_free(PIN_SCL);
	i2c_wait();
	pin_low(PIN_SDA);
	i2c_wait();
	pin_low(PIN_SCL);
}
static void i2c_stop(void)
{
	pin_low(PIN_SDA);
	i2c_wait();
	pin_free(PIN_SCL);
	i2c_wait();
	pin_free(PIN_SDA);
	i2c_wait();
}
#define TX_ADDR 0x50u /* 4.3.4, p. 56 */
static bool tx_send(const uint8_t *b, int n)
{
	i2c_start();
	bool ok = i2c_byte(TX_ADDR << 1);

	for (int i = 0; ok && i < n; i++) {
		ok = i2c_byte(b[i]);
	}
	i2c_stop();
	return ok;
}
static bool tx_write(uint8_t reg, uint8_t v) { return tx_send((const uint8_t[]){reg, v}, 2); } /* mode bits 00 + address */
static bool tx_cmd(uint8_t c) { return tx_send(&c, 1); }
static bool tx_read(uint8_t reg, bool space_b, uint8_t *v)
{
	i2c_start();
	bool ok = i2c_byte(TX_ADDR << 1) && (!space_b || i2c_byte(0xFB)) && i2c_byte(0x40 | reg);

	if (ok) {
		i2c_start();
		ok = i2c_byte(TX_ADDR << 1 | 1);
	}
	*v = 0;
	for (int i = 0; ok && i < 8; i++) {
		i2c_wait();
		pin_free(PIN_SCL);
		i2c_wait();
		*v = (uint8_t)(*v << 1 | funDigitalRead(PIN_SDA));
		pin_low(PIN_SCL);
	}
	if (ok) { /* one byte is enough: no acknowledge */
		i2c_wait();
		pin_free(PIN_SCL);
		i2c_wait();
		pin_low(PIN_SCL);
	}
	i2c_stop();
	return ok;
}
/* ---- the transmitter */
#define R_IO1 0x00u  /* table 20: 0x07 = both drivers, no clock on MCU_CLK */
#define R_IO2 0x01u  /* table 21: 0x04 = 5 V supply, stronger I2C output */
#define R_OP 0x02u   /* table 22: 0x80 = clock and regulators, 0x08 = field on */
#define R_ADC 0x25u  /* table 73 */
#define R_REG 0x2Cu  /* table 90: 0x80 = voltage set by hand, bits 6..3. In space B: table 91, bit 0 = current limit */
#define R_AUX 0x31u  /* table 98: 0x10 = clock is steady */
#define C_DEFAULT 0xC1u
#define C_AMP 0xD3u  /* 4.4.8: 25 us at most */
/* The amplifier's output without current, 0.1 mV: 5.28 V through R14's divider makes 0.76 V, and its own offset of 13 mV (CH32V003
 * datasheet table 3-26) moves that by 0.42 V at most. Anything else is a dead amplifier or a broken resistor. */
#define ZERO_MIN 3000u
#define ZERO_MAX 13000u
struct tx { uint8_t step, drive; bool rf; uint32_t zero; };

/* One call every step. Brings the chip up, takes the zero with the field off, then follows the logic. */
static void tx_step(struct tx *t, const struct ch_out *out, struct ch_in *in)
{
	uint8_t v = 0, lim = 0, amp = 0;
	bool ok = true;

	in->tx_ready = in->tx_limit = in->tx_zero_bad = false;
	in->tx_ma10 = in->tx_amp = 0;
	if (!out->boost) {
		*t = (struct tx){0};
		return;
	}
	if (t->step < 5) { /* 100 ms for the 5 V supply to rise */
		t->step++;
		return;
	}
	if (t->step == 5) {
		ok = tx_cmd(C_DEFAULT) && tx_write(R_IO1, 0x07) && tx_write(R_IO2, 0x04) && tx_write(R_REG, 0x80 | LK_REG[0] << 3) && tx_write(R_OP, 0x80);
		t->step = ok ? 6 : 5;
		return;
	}
	if (!tx_read(R_AUX, false, &v) || !(v & 0x10)) {
		return; /* no answer, or the clock does not run (yet) */
	}
	if (t->step < 10) { /* zero: everything but the field, four steps */
		t->zero += shunt_out(in->cell_mv);
		if (++t->step == 10) {
			t->zero /= 4;
		}
		return;
	}
	if (t->zero < ZERO_MIN || t->zero > ZERO_MAX) {
		in->tx_zero_bad = true;
		return;
	}
	if (out->rf != t->rf || out->drive != t->drive) {
		/* charger_sm.c keeps drive < LK_DRIVES; guard the table lookup here too, in case that ever stops holding */
		const uint8_t d = out->drive < LK_DRIVES ? out->drive : LK_DRIVES - 1;
		ok = tx_write(R_REG, (uint8_t)(0x80 | LK_REG[d] << 3)) && tx_write(R_OP, out->rf ? 0x88 : 0x80);
		if (!ok) {
			return; /* the next step writes it again */
		}
		t->rf = out->rf;
		t->drive = out->drive;
	}
	if (t->rf) {
		uint32_t u = shunt_out(in->cell_mv);

		/* 0.1 mV at the output / (31.86 x 0.22 ohm) = 0.01427 mA; R14 takes 0.45 % of the signal */
		in->tx_ma10 = u > t->zero ? (uint16_t)((u - t->zero) * 1427u / 10000u) : 0;
		ok = ok && tx_cmd(C_AMP);
		Delay_Us(40);
		ok = ok && tx_read(R_ADC, false, &amp) && tx_read(R_REG, true, &lim);
	}
	in->tx_amp = amp;
	in->tx_limit = lim & 1;
	in->tx_ready = ok;
}

static void bus_off(void) /* transmitter without supply: hold the lines low, so nothing flows into it */
{
	funDigitalWrite(PIN_SDA, 0);
	funDigitalWrite(PIN_SCL, 0);
	funPinMode(PIN_SDA, GPIO_CFGLR_OUT_10Mhz_OD);
	funPinMode(PIN_SCL, GPIO_CFGLR_OUT_10Mhz_OD);
	EXTEN->EXTEN_CTR &= ~EXTEN_OPA_EN;
}
static void bus_on(void)
{
	pin_free(PIN_SDA);
	pin_free(PIN_SCL);
	EXTEN->EXTEN_CTR = (EXTEN->EXTEN_CTR & ~(EXTEN_OPA_PSEL | EXTEN_OPA_NSEL)) | EXTEN_OPA_EN; /* PA2 plus, PA1 minus */
}
static void in_pullup(int pin)
{
	funPinMode(pin, GPIO_CFGLR_IN_PUPD);
	funDigitalWrite(pin, 1);
}
static void board_init(void)
{
	funGpioInitAll();
	funDigitalWrite(PIN_BOOST, 0);
	funPinMode(PIN_BOOST, GPIO_CFGLR_OUT_10Mhz_PP);
	for (int i = 0; i < 4; i++) {
		funDigitalWrite(LIGHT[i], 0);
		funPinMode(LIGHT[i], GPIO_CFGLR_OUT_10Mhz_PP);
	}
	in_pullup(PIN_FULL_N);
	in_pullup(PIN_CHG_N);
	in_pullup(PIN_BAND_N);
	in_pullup(PIN_BTN_N);
	funPinMode(PIN_USB, GPIO_CFGLR_IN_FLOAT); /* R24 holds it low */
	funDigitalWrite(PIN_LINK, 0);
	funPinMode(PIN_LINK, GPIO_CFGLR_OUT_10Mhz_PP);
	funDigitalWrite(PIN_ERR, 0);
	funPinMode(PIN_ERR, GPIO_CFGLR_OUT_10Mhz_PP);
	bus_off();
	funPinMode(PA1, GPIO_CFGLR_IN_ANALOG);
	funPinMode(PA2, GPIO_CFGLR_IN_ANALOG);
	funPinMode(PD4, GPIO_CFGLR_IN_ANALOG);
	/* wake-up lines: 2 = button (port D), 4 = band, 5 = USB (port C), both edges */
	RCC->APB2PCENR |= RCC_AFIOEN;
	AFIO->EXTICR = (AFIO->EXTICR & ~((0x3u << 4) | (0xFu << 8))) | (0x3u << 4) | (0x2u << 8) | (0x2u << 10);
	const uint32_t m = EXTI_Line2 | EXTI_Line4 | EXTI_Line5;
	EXTI->EVENR |= m;
	EXTI->RTENR |= m;
	EXTI->FTENR |= m;
	RCC->APB1PCENR |= RCC_APB1Periph_PWR;
	adc_init();
}
static uint8_t wake_pins(void)
{
	return (uint8_t)(funDigitalRead(PIN_USB) | funDigitalRead(PIN_BAND_N) << 1 | funDigitalRead(PIN_BTN_N) << 2);
}
/* Sleeps until a pin changes or 7.2 s are over; returns the time slept */
static uint32_t standby(void)
{
	uint8_t before = wake_pins();

	funDigitalWrite(PIN_BOOST, 0);
	bus_off();
	ADC1->CTLR2 &= ~ADC_ADON;
	RCC->RSTSCKR |= RCC_LSION;
	while (!(RCC->RSTSCKR & RCC_LSIRDY)) {
	}
	EXTI->EVENR |= EXTI_Line9;
	EXTI->FTENR |= EXTI_Line9;
	PWR->AWUPSC = PWR_AWU_Prescaler_61440;
	PWR->AWUWR = AWU_MAX - 1;
	PWR->AWUCSR |= 1u << 1;
	wdt_sleep();
	PWR->CTLR |= PWR_CTLR_PDDS;
	PFIC->SCTLR |= 1u << 2;
	__WFE();
	SystemInit();
	wdt_run();
	PFIC->SCTLR &= ~(1u << 2);
	adc_init();
	return wake_pins() == before ? AWU_MAX * AWU_STEP_MS : 0;
}
int main(void)
{
	static struct ch_sm sm;
	static struct tx tx;
	struct ch_out out = {0};
	uint32_t ms = 0, next;

	SystemInit();
	__set_DEBUG_CR(__get_DEBUG_CR() | DBGMCU_IWDG_STOP);
	bool hung = RCC->RSTSCKR & RCC_IWDGRSTF;

	RCC->RSTSCKR |= RCC_RMVF; /* forget the cause, so that the next reset shows its own */
	RCC->RSTSCKR &= ~RCC_RMVF;
	IWDG->CTLR = CTLR_KEY_Enable;
	wdt_run();
	board_init();
	(hung ? ch_hung : ch_init)(&sm, 0);
	next = SysTick->CNT;
	for (;;) {
		struct ch_in in = {
			.now_ms = ms, .cell_mv = cell_mv(), .band = !funDigitalRead(PIN_BAND_N), .button = !funDigitalRead(PIN_BTN_N),
			.usb = funDigitalRead(PIN_USB), .usb_chg = !funDigitalRead(PIN_CHG_N), .usb_full = !funDigitalRead(PIN_FULL_N),
		};
		tx_step(&tx, &out, &in);
		ch_step(&sm, &in, &out);
		if (out.boost && in.band) {
			if (!funDigitalRead(PIN_BOOST)) {
				bus_on();
			}
			funDigitalWrite(PIN_BOOST, 1);
		} else {
			funDigitalWrite(PIN_BOOST, 0); /* the field goes with the supply */
			bus_off();
		}
		funDigitalWrite(PIN_LINK, out.link);
		funDigitalWrite(PIN_ERR, out.err);
		for (int i = 0; i < 4; i++) {
			funDigitalWrite(LIGHT[i], (out.lights >> i) & 1);
		}
		IWDG->CTLR = CTLR_KEY_Reload; /* here only: once per finished step */
		if (out.sleep_ok && ms > 5000u) { /* awake for 5 s after reset, so a programmer always gets in */
			ms += standby();
			next = SysTick->CNT;
		}
		next += CH_STEP_MS * TICKS_PER_MS;
		while ((int32_t)(SysTick->CNT - next) < 0) {
		}
		ms += CH_STEP_MS;
	}
}
