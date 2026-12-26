/* From a circuit simulation of the link. SIMULATED VALUES: measure them on the first built pack and band.
 * Currents are what the driver takes from its regulator, in 0.1 mA. Four drive voltages: 3.6, 4.2, 4.8, 5.1 V. */
#ifndef LOOP0_LINK_TABLE_H_
#define LOOP0_LINK_TABLE_H_
#include <stdint.h>
#define LK_DRIVES 4u
static const uint8_t LK_REG[LK_DRIVES] = {0, 6, 12, 15}; /* rege bits, DS13541 table 92: 3.6 V + 0.1 V each */
static const uint16_t LK_IDLE[LK_DRIVES] = {119, 137, 153, 160};  /* per cent of the current at the start. Below: the band no longer charges */
static const uint16_t LK_UP[LK_DRIVES] = {0, 723, 1436, 1600};      /* above: the band gets too little voltage, take the next drive */
static const uint16_t LK_DOWN[LK_DRIVES] = {0, 0, 580, 1193};    /* below: the next lower drive is enough */
static const uint16_t LK_MAX[LK_DRIVES] = {1638, 2097, 2328, 2428}; /* above: more than a band can take */
static const uint8_t LK_ALONE[LK_DRIVES] = {111, 130, 148, 158};    /* coil signal above this: no band on the coil */
#define LK_FIRST_MAX 929u /* at the first drive, before the band charges in earnest: more is lost in metal */
#endif
