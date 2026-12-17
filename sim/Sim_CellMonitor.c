#include "Sim_CellMonitor.h"

static uint16 Sim_CellMv[CELLMON_NUM_CELLS];
static uint8  Sim_CorruptPec;
static uint8  Sim_NoResponse;

void SimCellMon_Reset(void)
{
    uint8 i;
    for (i = 0u; i < CELLMON_NUM_CELLS; i++) {
        Sim_CellMv[i] = 3700u + (uint16)(i * 5u);
    }
    Sim_CorruptPec = 0u;
    Sim_NoResponse = 0u;
}

void SimCellMon_SetCellMv(uint8 Cell, uint16 Millivolt)
{
    if (Cell < CELLMON_NUM_CELLS) {
        Sim_CellMv[Cell] = Millivolt;
    }
}

void SimCellMon_SetCorruptPec(uint8 Enable)  { Sim_CorruptPec = Enable; }
void SimCellMon_SetNoResponse(uint8 Enable)  { Sim_NoResponse = Enable; }

Std_ReturnType SimCellMon_Transfer(const uint8 *Tx, uint8 *Rx)
{
    if (Sim_NoResponse != 0u) {
        return E_NOT_OK;                       /* SPI sequence failed / timeout */
    }
    if (Cdd_Frame_CheckRequest(Tx) != E_OK) {
        return E_NOT_OK;                       /* wrong PEC: the chip ignores the request */
    }
    if ((Tx[0] != CELLMON_CMD_READ_CELL) || (Tx[1] >= CELLMON_NUM_CELLS)) {
        return E_NOT_OK;
    }

    Cdd_Frame_BuildAnswer(Rx, Sim_CellMv[Tx[1]]);
    if (Sim_CorruptPec != 0u) {
        Rx[7] ^= 0xFFu;                        /* simulate a bit error on the bus */
    }
    return E_OK;
}
