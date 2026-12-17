#include "CellMonitorChip.h"

static uint16 SimChip_CellMv[CELLMON_NUM_CELLS];
static uint8  SimChip_CorruptCrc;
static uint8  SimChip_NoResponse;

/* CRC-8, polynomial 0x07, init 0x00 (simple and common in SPI protocols) */
uint8 CellMon_Crc8(const uint8 *Data, uint8 Length)
{
    uint8 crc = 0u;
    uint8 i;
    uint8 bit;

    for (i = 0u; i < Length; i++) {
        crc ^= Data[i];
        for (bit = 0u; bit < 8u; bit++) {
            if ((crc & 0x80u) != 0u) {
                crc = (uint8)((uint8)(crc << 1) ^ 0x07u);
            } else {
                crc = (uint8)(crc << 1);
            }
        }
    }
    return crc;
}

void SimChip_Reset(void)
{
    uint8 i;
    for (i = 0u; i < CELLMON_NUM_CELLS; i++) {
        SimChip_CellMv[i] = 3700u + (uint16)(i * 5u);
    }
    SimChip_CorruptCrc = 0u;
    SimChip_NoResponse = 0u;
}

void SimChip_SetCellMv(uint8 Cell, uint16 Millivolt)
{
    if (Cell < CELLMON_NUM_CELLS) {
        SimChip_CellMv[Cell] = Millivolt;
    }
}

void SimChip_SetCorruptCrc(uint8 Enable)  { SimChip_CorruptCrc = Enable; }
void SimChip_SetNoResponse(uint8 Enable)  { SimChip_NoResponse = Enable; }

Std_ReturnType SimChip_Transfer(const uint8 *Tx, uint8 *Rx)
{
    uint8 cell;

    if (SimChip_NoResponse != 0u) {
        return E_NOT_OK;                       /* SPI sequence failed / timeout */
    }
    if ((Tx[0] != CELLMON_CMD_READ) || (Tx[1] >= CELLMON_NUM_CELLS)) {
        return E_NOT_OK;
    }

    cell  = Tx[1];
    Rx[0] = 0x00u;                             /* status: no chip-internal fault */
    Rx[1] = (uint8)(SimChip_CellMv[cell] >> 8);
    Rx[2] = (uint8)(SimChip_CellMv[cell] & 0xFFu);
    Rx[3] = CellMon_Crc8(Rx, 3u);
    if (SimChip_CorruptCrc != 0u) {
        Rx[3] ^= 0xFFu;                        /* simulate a bit error on the bus */
    }
    return E_OK;
}
