/* Simulated cell-monitor chip (think of an AFE such as an ADBMS device, heavily simplified).
 *
 * Frame format (4 bytes each way):
 *   TX: [CMD_READ_CELL, cell index, 0x00, 0x00]
 *   RX: [status, voltage high byte, voltage low byte, CRC-8 over the first 3 bytes]
 */
#ifndef CELLMONITORCHIP_H
#define CELLMONITORCHIP_H

#include "Std_Types.h"

#define CELLMON_FRAME_LEN   4u
#define CELLMON_CMD_READ    0x01u
#define CELLMON_NUM_CELLS   4u

uint8 CellMon_Crc8(const uint8 *Data, uint8 Length);

/* Chip behaviour */
Std_ReturnType SimChip_Transfer(const uint8 *Tx, uint8 *Rx);

/* Test / demo controls to inject faults */
void SimChip_Reset(void);
void SimChip_SetCellMv(uint8 Cell, uint16 Millivolt);
void SimChip_SetCorruptCrc(uint8 Enable);
void SimChip_SetNoResponse(uint8 Enable);

#endif /* CELLMONITORCHIP_H */
