/* Programs and tests the LOOP0 GreenPAK (SLG46826V, U5) before it is soldered to the band.
   Use a 3.3 V Arduino board. Never a 5 V one: every pin must stay below the chip's own supply.

     chip pin    1 VDD, 14 VDD2   3.3 V, with 100 nF to ground
                 11 GND           ground
                 8 SCL, 9 SDA     I2C, with 4.7k to 3.3 V
                 13, 16, 17       KICK, CHARGER, ALLOWED below
                 2, 12, 18        LED, TRIPPED, RESET below. 12 and 18 use the board's own pull-ups

   Serial monitor at 115200: p = program and check, v = check only, t = test all functions (about 50 s) */
#include <Wire.h>
#include "gpak.h"
#include "loop0_greenpak_image.h"

/* Change these to the pins you wired */
const int PIN_KICK = 25, PIN_CHARGER = 26, PIN_ALLOWED = 27;
const int PIN_LED = 32, PIN_TRIPPED = 33, PIN_RESET = 14;

static int bus_write(void *, uint8_t address, const uint8_t *data, unsigned length) {
  Wire.beginTransmission(address);
  if (length) Wire.write(data, length);
  return Wire.endTransmission();
}
static int bus_read(void *, uint8_t address, uint8_t first, uint8_t *data, unsigned length) {
  Wire.beginTransmission(address);
  Wire.write(first);
  if (Wire.endTransmission(false)) return 1;
  if (Wire.requestFrom((int)address, (int)length) != (int)length) return 1;
  for (unsigned i = 0; i < length; i++) data[i] = (uint8_t)Wire.read();
  return 0;
}
static void bus_wait(void *, unsigned ms) { delay(ms); }
static const gpak_bus_t BUS = { 0, bus_write, bus_read, bus_wait };

static int board_pin(int chip_pin) {
  switch (chip_pin) {
    case 2: return PIN_LED;
    case 12: return PIN_TRIPPED;
    case 13: return PIN_KICK;
    case 16: return PIN_CHARGER;
    case 17: return PIN_ALLOWED;
    default: return PIN_RESET;
  }
}
static void bench_set(void *, int pin, int level) { digitalWrite(board_pin(pin), level); }
static int bench_get(void *, int pin) { return digitalRead(board_pin(pin)); }
static uint32_t bench_ms(void *) { return millis(); }
static void bench_say(void *, const char *step, int ok, uint32_t ms) {
  Serial.print(ok ? "ok      " : "FAILED  "); Serial.print(step); Serial.print("  ("); Serial.print((unsigned long)ms); Serial.println(" ms)");
}
static const gpak_bench_t BENCH = { 0, bench_set, bench_get, bench_ms, bench_say };

static bool answer(gpak_result_t r, const gpak_report_t &rep) {
  if (r == GPAK_OK) { Serial.print("ok, file version "); Serial.print(rep.version); Serial.print(", pages written: "); Serial.println(rep.pages_written); return true; }
  Serial.print("FAILED: "); Serial.print(gpak_text(r)); Serial.print(", at 0x"); Serial.println(rep.failed_at, HEX);
  return false;
}
void setup() {
  Serial.begin(115200);
  digitalWrite(PIN_KICK, LOW); digitalWrite(PIN_CHARGER, HIGH); digitalWrite(PIN_ALLOWED, LOW);
  pinMode(PIN_KICK, OUTPUT); pinMode(PIN_CHARGER, OUTPUT); pinMode(PIN_ALLOWED, OUTPUT);
  pinMode(PIN_LED, INPUT); pinMode(PIN_TRIPPED, INPUT_PULLUP); pinMode(PIN_RESET, INPUT_PULLUP);
  Wire.begin();
  Wire.setClock(100000);
  Serial.println("LOOP0 GreenPAK programmer: p = program, v = check, t = test");
}
void loop() {
  gpak_report_t rep;
  switch (Serial.read()) {
    case 'p': answer(gpak_program(&BUS, loop0_greenpak_image, &rep), rep); break;
    case 'v': answer(gpak_verify(&BUS, loop0_greenpak_image, &rep), rep); break;
    case 't': {
      if (!answer(gpak_verify(&BUS, loop0_greenpak_image, &rep), rep)) break;
      digitalWrite(PIN_KICK, LOW);
      gpak_restart(&BUS, rep.code);
      int bad = gpak_bench_test(&BENCH);
      Serial.println(bad ? "FAILED: do not use this chip" : "All functions passed");
      break;
    }
  }
}
