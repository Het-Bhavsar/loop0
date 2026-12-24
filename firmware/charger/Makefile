# make test: the logic on this computer.  tools/build.sh: the image for the chip, in Docker.
OUT := build
HOSTCC ?= cc
.PHONY: test
test: $(OUT)/test_charger
	./$(OUT)/test_charger
$(OUT)/test_charger: src/charger_sm.c src/charger_sm.h tests/test_charger.c
	@mkdir -p $(OUT)
	$(HOSTCC) -std=c11 -O1 -g -Wall -Wextra -Werror -Isrc -fsanitize=address,undefined -o $@ src/charger_sm.c tests/test_charger.c
ifdef CH32FUN
TARGET := $(OUT)/loop0_charger
TARGET_MCU := CH32V003
ADDITIONAL_C_FILES := src/charger_sm.c
EXTRA_CFLAGS := -Isrc -Wall -Wextra
include $(CH32FUN)/ch32fun.mk
$(OUT)/loop0_charger.c: src/main.c
	@mkdir -p $(OUT)
	printf '#include "main.c"\n' > $@
firmware: $(OUT)/loop0_charger.c $(TARGET).bin
endif
