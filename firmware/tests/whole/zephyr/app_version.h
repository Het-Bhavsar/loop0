/* from app/VERSION, like Zephyr does it; the Makefile gives the numbers. After an update the band runs a "newer" one: LOOP0_MINOR */
#include "whole.h"
extern int fw_minor;
#define APP_VERSION_MAJOR 0
#define APP_VERSION_MINOR fw_minor
