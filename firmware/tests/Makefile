.PHONY: all test sim afe nand health dsp
CF=-std=c11 -D_GNU_SOURCE -Wall -Wextra -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -I../core -Wno-unused-function
# Ambiq's nsx-physiokit, not changed, with a stand-in for Arm's library
PK=../third_party/nsx-physiokit
PKC=$(PK)/src/pk_ppg.c $(PK)/src/pk_hrv.c $(PK)/src/pk_imu.c $(PK)/src/pk_math.c $(PK)/src/pk_filter.c
PKI=-Ihost_dsp -I$(PK)/includes-api
all: test sim
test: test_core.c ../core/lp0_core.c ../core/lp0_raw.c sim.h
	$(CC) $(CF) test_core.c ../core/lp0_core.c ../core/lp0_raw.c -lm -o test && ./test
sim: band_sim.c ../core/lp0_health.c ../core/lp0_core.c ../core/lp0_raw.c ../drivers/mt29f4g.c sim.h nand_sim.h
	$(CC) $(CF) $(PKI) band_sim.c ../core/lp0_health.c $(PKC) ../core/lp0_core.c ../core/lp0_raw.c ../drivers/mt29f4g.c -lm -o band_sim
all: afe
afe: test_adpd4100.c ../drivers/adpd4100.c ../drivers/adpd4100.h
	$(CC) $(CF) test_adpd4100.c ../drivers/adpd4100.c -lm -o test_adpd4100 && ./test_adpd4100
	$(CC) $(CF) -DLP0_SENSOR_E5 test_adpd4100.c ../drivers/adpd4100.c -lm -o test_adpd4100_e5 && ./test_adpd4100_e5 > /dev/null
all: nand
nand: test_nand.c nand_sim.h ../drivers/mt29f4g.c ../drivers/mt29f4g.h ../core/lp0_raw.c ../core/lp0_raw.h ../core/lp0_core.c
	$(CC) $(CF) test_nand.c ../drivers/mt29f4g.c ../core/lp0_raw.c ../core/lp0_core.c -lm -o test_nand && ./test_nand
all: health
health: test_health.c sim.h ../core/lp0_health.c ../core/lp0_health.h ../core/lp0_core.c ../core/lp0_raw.c
	cd $(PK) && shasum -a 256 -c SHA256SUMS --quiet
	$(CC) $(CF) $(PKI) test_health.c ../core/lp0_health.c $(PKC) ../core/lp0_core.c ../core/lp0_raw.c -lm -o test_health && ./test_health
# The same tests on Arm's own library, as on the band: git clone -b v1.17.0 https://github.com/ARM-software/CMSIS-DSP, then make dsp CMSIS_DSP=folder
D=$(CMSIS_DSP)/Source
dsp:
	$(CC) -std=c11 -D_GNU_SOURCE -D__GNUC_PYTHON__ -O2 -w -I../core -I$(CMSIS_DSP)/Include -I$(CMSIS_DSP)/PrivateInclude -I$(PK)/includes-api test_health.c ../core/lp0_health.c $(PKC) ../core/lp0_core.c ../core/lp0_raw.c \
	$(D)/StatisticsFunctions/arm_mean_f32.c $(D)/StatisticsFunctions/arm_std_f32.c $(D)/StatisticsFunctions/arm_var_f32.c $(D)/StatisticsFunctions/arm_rms_f32.c $(D)/StatisticsFunctions/arm_max_f32.c \
	$(D)/BasicMathFunctions/arm_dot_prod_f32.c $(D)/BasicMathFunctions/arm_offset_f32.c $(D)/BasicMathFunctions/arm_scale_f32.c $(D)/BasicMathFunctions/arm_sub_f32.c $(D)/SupportFunctions/arm_fill_f32.c \
	$(D)/FilteringFunctions/arm_biquad_cascade_df1_f32.c $(D)/FilteringFunctions/arm_biquad_cascade_df1_init_f32.c $(D)/FastMathFunctions/arm_cos_f32.c $(D)/CommonTables/arm_common_tables.c -lm -o test_health_dsp && ./test_health_dsp
