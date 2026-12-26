/* The motion chip: TDK's own code talks to a made-up one */
#include "whole.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(c, m) do { if (!(c)) { fprintf(stderr, "motion chip model: %s\n", m); exit(4); } } while (0)
#include "../icm_sim.h"
#include "icm45686.h"
struct icm45686_data imu_data;
void imu_power(void) { power_up(); imu_data.driver = chip(); }
bool imu_tapped(int times) { int was = pins; tap(times); return pins > was; }
