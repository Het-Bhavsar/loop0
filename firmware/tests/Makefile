.PHONY: all test sim afe nand tap charge app ble update health whole dsp
# off, as on a Mac by default: on Linux it makes the storage test take many minutes
export ASAN_OPTIONS=detect_stack_use_after_return=0
# memory nobody set holds rubbish, not a lucky zero
RUBBISH=-ftrivial-auto-var-init=pattern
CF=$(RUBBISH) -std=c11 -D_GNU_SOURCE -Wall -Wextra -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -I../core -Wno-unused-function
# Ambiq's nsx-physiokit, not changed, with a stand-in for Arm's library
PK=../third_party/nsx-physiokit
PKC=$(PK)/src/pk_ppg.c $(PK)/src/pk_hrv.c $(PK)/src/pk_imu.c $(PK)/src/pk_math.c $(PK)/src/pk_filter.c
PKI=-Ihost_dsp -I$(PK)/includes-api
all: test sim
test: test_core.c ../core/lp0_core.c ../core/lp0_raw.c sim.h
	$(CC) $(CF) test_core.c ../core/lp0_core.c ../core/lp0_raw.c -lm -o test && ./test
sim: band_sim.c night_sim.h ../core/lp0_health.c ../core/lp0_core.c ../core/lp0_raw.c ../drivers/mt29f4g.c sim.h nand_sim.h
	$(CC) $(CF) -DFSIZE='(256 * 4096)' $(PKI) band_sim.c ../core/lp0_health.c $(PKC) ../core/lp0_core.c ../core/lp0_raw.c ../drivers/mt29f4g.c -lm -o band_sim
all: afe
afe: test_adpd4100.c adpd_sim.h ../drivers/adpd4100.c ../drivers/adpd4100.h
	$(CC) $(CF) test_adpd4100.c ../drivers/adpd4100.c -lm -o test_adpd4100 && ./test_adpd4100
	$(CC) $(CF) -DLP0_SENSOR_E5 test_adpd4100.c ../drivers/adpd4100.c -lm -o test_adpd4100_e5 && ./test_adpd4100_e5 > /dev/null
all: nand
nand: test_nand.c nand_sim.h ../drivers/mt29f4g.c ../drivers/mt29f4g.h ../core/lp0_raw.c ../core/lp0_raw.h ../core/lp0_core.c
	$(CC) $(CF) test_nand.c ../drivers/mt29f4g.c ../core/lp0_raw.c ../core/lp0_core.c -lm -o test_nand && ./test_nand
# Double tap: TDK's own code for the motion chip, not changed, against a made-up chip
TDK=../third_party/tdk-icm456xx
all: tap
TAPC=test_tap.c ../drivers/icm45686_tap.c $(TDK)/icm456xx/imu/inv_imu_driver.c $(TDK)/icm456xx/imu/inv_imu_edmp.c $(TDK)/icm456xx/imu/inv_imu_transport.c
tap: test_tap.c icm_sim.h ../drivers/icm45686_tap.c ../drivers/icm45686_tap.h
	cd $(TDK) && shasum -a 256 -c SHA256SUMS --quiet
	$(CC) $(RUBBISH) -std=c11 -O0 -DCONFIG_USE_EMD_ICM45686=1 -I$(TDK) $(TAPC) -o test_tap_plain && ./test_tap_plain > /dev/null
	$(CC) $(CF) -DCONFIG_USE_EMD_ICM45686=1 -I$(TDK) $(TAPC) -o test_tap && ./test_tap
all: charge
charge: test_bq21061.c ../drivers/bq21061.c ../drivers/bq21061.h
	$(CC) $(CF) test_bq21061.c ../drivers/bq21061.c -o test_bq21061 && ./test_bq21061
all: health
health: test_health.c sim.h ../core/lp0_health.c ../core/lp0_health.h ../core/lp0_core.c ../core/lp0_raw.c
	cd $(PK) && shasum -a 256 -c SHA256SUMS --quiet
	$(CC) $(CF) $(PKI) test_health.c ../core/lp0_health.c $(PKC) ../core/lp0_core.c ../core/lp0_raw.c -lm -o test_health && ./test_health
# The band's main loop, app/src/main.c, on made-up hardware
all: app
APPC=../core/lp0_core.c ../core/lp0_raw.c ../core/lp0_health.c $(PKC)
app: test_app.c ../app/src/main.c ../app/src/app.h ../drivers/bq21061.c host_zephyr/host.h $(APPC)
	$(CC) $(CF) -Wno-unused-parameter -Ihost_zephyr -I../app/src $(PKI) test_app.c ../drivers/bq21061.c $(APPC) -lm -o test_app && ./test_app
# The band's radio code, app/src/ble.c, on a made-up radio
all: ble
ble: test_ble.c ../app/src/ble.c ../app/src/app.h host_zephyr/bluetooth/fake_bt.h
	$(CC) $(CF) -Ihost_zephyr/bluetooth -I../app/src $(PKI) test_ble.c -o test_ble && ./test_ble
# New firmware: the band's rules, app/src/update.c
all: update
update: test_update.c ../app/src/update.c ../app/src/app.h host_zephyr/update/fake_mgmt.h
	$(CC) $(CF) -Ihost_zephyr/update -I../app/src test_update.c -o test_update && ./test_update
# All of it at once: pairing, pulse, sleep, ECG, raw data, taps, updates. journey.py drives it, and the app's tests
all: whole
WHOLE=whole_band.c whole/chip_afe.c whole/chip_nand.c whole/chip_imu.c $(wildcard ../app/src/*.c) ../drivers/adpd4100.c ../drivers/mt29f4g.c ../drivers/bq21061.c ../drivers/icm45686_tap.c $(APPC) $(filter %/inv_imu_driver.c %/inv_imu_edmp.c %/inv_imu_transport.c,$(TAPC))
whole: whole_band
whole_band: $(WHOLE) $(wildcard whole/*.h) adpd_sim.h icm_sim.h nand_sim.h night_sim.h sim.h ../app/src/app.h
	$(CC) $(RUBBISH) -std=c11 -D_GNU_SOURCE -Wall -Wextra -Wno-unused-function -Wno-unused-parameter -Wno-deprecated-declarations -g -O2 -fsanitize=undefined -fno-sanitize-recover=all -Dmain=band_main -DCONFIG_USE_EMD_ICM45686=1 -Iwhole -I../app/src -I../drivers -I../core -I$(TDK) -I$(TDK)/icm456xx/imu $(PKI) $(WHOLE) -lm -o whole_band
# The same tests on Arm's own library, as on the band: git clone -b v1.17.0 https://github.com/ARM-software/CMSIS-DSP, then make dsp CMSIS_DSP=folder
D=$(CMSIS_DSP)/Source
dsp:
	$(CC) -std=c11 -D_GNU_SOURCE -D__GNUC_PYTHON__ -O2 -w -I../core -I$(CMSIS_DSP)/Include -I$(CMSIS_DSP)/PrivateInclude -I$(PK)/includes-api test_health.c ../core/lp0_health.c $(PKC) ../core/lp0_core.c ../core/lp0_raw.c \
	$(D)/StatisticsFunctions/arm_mean_f32.c $(D)/StatisticsFunctions/arm_std_f32.c $(D)/StatisticsFunctions/arm_var_f32.c $(D)/StatisticsFunctions/arm_rms_f32.c $(D)/StatisticsFunctions/arm_max_f32.c \
	$(D)/BasicMathFunctions/arm_dot_prod_f32.c $(D)/BasicMathFunctions/arm_offset_f32.c $(D)/BasicMathFunctions/arm_scale_f32.c $(D)/BasicMathFunctions/arm_sub_f32.c $(D)/SupportFunctions/arm_fill_f32.c \
	$(D)/FilteringFunctions/arm_biquad_cascade_df1_f32.c $(D)/FilteringFunctions/arm_biquad_cascade_df1_init_f32.c $(D)/FastMathFunctions/arm_cos_f32.c $(D)/CommonTables/arm_common_tables.c -lm -o test_health_dsp && ./test_health_dsp
