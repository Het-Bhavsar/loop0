/* LOOPØ slide-on charger pack, CH32V003F4U6 (U4). The hardware around charger_sm.c.
 * The logic runs every 20 ms while anything is going on; otherwise the chip sleeps and a pin wakes it.
 * The watchdog (100 ms awake, 8.2 s asleep) resets a hung chip; at reset BOOST_EN floats and R8 pulls it low, so the transmitter stops.
 * NOT RUN ON HARDWARE YET. */
#include "ch32fun.h"
#include "charger_sm.h"

#define PIN_FULL_N PA1
#define PIN_CHG_N PA2
#define PIN_TX_ON PC1
#define PIN_TX_ERR PC2
#define PIN_BOOST PC3
#define PIN_BAND_N PC4
#define PIN_USB PC5
#define PIN_BTN_N PD2
static const uint8_t LIGHT[4] = {PD6, PD5, PD4, PD3}; /* LV1..LV4 */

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
static uint16_t cell_mv(void)
{
	uint32_t s = 0;

	for (int i = 0; i < 16; i++) {
		ADC1->CTLR2 |= ADC_SWSTART;
		while (!(ADC1->STATR & ADC_EOC)) {
		}
		s += ADC1->RDATAR;
	}
	return s ? (uint16_t)(1200u * 1023u * 16u / s) : 0; /* 1.2 V reference */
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
	/* the lights D5 and D6 sit on these two lines and hold them low while the transmitter is off */
	funPinMode(PIN_TX_ON, GPIO_CFGLR_IN_FLOAT);
	funPinMode(PIN_TX_ERR, GPIO_CFGLR_IN_FLOAT);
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
	struct ch_out out = {0};
	uint32_t ms = 0, next;

	SystemInit();
	__set_DEBUG_CR(__get_DEBUG_CR() | DBGMCU_IWDG_STOP);
	IWDG->CTLR = CTLR_KEY_Enable;
	wdt_run();
	board_init();
	ch_init(&sm, 0);
	next = SysTick->CNT;
	for (;;) {
		struct ch_in in = {
			.now_ms = ms, .cell_mv = cell_mv(), .band = !funDigitalRead(PIN_BAND_N), .button = !funDigitalRead(PIN_BTN_N),
			.usb = funDigitalRead(PIN_USB), .usb_chg = !funDigitalRead(PIN_CHG_N), .usb_full = !funDigitalRead(PIN_FULL_N),
			.tx_on = funDigitalRead(PIN_TX_ON), .tx_err = funDigitalRead(PIN_TX_ERR),
		};
		ch_step(&sm, &in, &out);
		funDigitalWrite(PIN_BOOST, out.boost && in.band);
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
