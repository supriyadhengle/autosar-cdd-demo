/* Simulated cell monitor chip (demo version, see Sim_Common.h for the frame format). */
#ifndef SIM_CELLMONITOR_H
#define SIM_CELLMONITOR_H

#include "Sim_Common.h"

#define CELLMON_CMD_READ_CELL   0x01u   /* parameter byte = cell number, answer = voltage in mV */
#define CELLMON_NUM_CELLS       4u      /* the demo simulates 4 cells */

Std_ReturnType SimCellMon_Transfer(const uint8 *Tx, uint8 *Rx);

/* Test / demo controls to inject faults */
void SimCellMon_Reset(void);
void SimCellMon_SetCellMv(uint8 Cell, uint16 Millivolt);
void SimCellMon_SetCorruptPec(uint8 Enable);
void SimCellMon_SetNoResponse(uint8 Enable);

#endif /* SIM_CELLMONITOR_H */
