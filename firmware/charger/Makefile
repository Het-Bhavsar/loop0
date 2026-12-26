# make test: the logic on this computer.  make firmware CH32FUN=<folder of ch32fun>: the image for the chip.
OUT := build
HOSTCC ?= cc
.PHONY: test
test: $(OUT)/test_charger
	./$(OUT)/test_charger
$(OUT)/test_charger: src/charger_sm.c src/charger_sm.h src/link_table.h tests/link_sim.h tests/test_charger.c
	@mkdir -p $(OUT)
	$(HOSTCC) -std=c11 -O1 -g -Wall -Wextra -Werror -Wno-misleading-indentation -Isrc -Itests -fsanitize=address,undefined -o $@ src/charger_sm.c tests/test_charger.c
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
