/* Simulated battery pack monitor chip, used here for pack current only
 * (demo version, see Sim_Common.h for the frame format). */
#ifndef SIM_PACKMONITOR_H
#define SIM_PACKMONITOR_H

#include "Sim_Common.h"

#define PACKMON_CMD_READ_CURRENT  0x02u   /* answer = pack current, unit 0.1 A */

Std_ReturnType SimPackMon_Transfer(const uint8 *Tx, uint8 *Rx);

/* Test / demo controls to inject faults */
void SimPackMon_Reset(void);
void SimPackMon_SetCurrent01A(uint16 Current01A);
void SimPackMon_SetCorruptPec(uint8 Enable);
void SimPackMon_SetNoResponse(uint8 Enable);

#endif /* SIM_PACKMONITOR_H */
