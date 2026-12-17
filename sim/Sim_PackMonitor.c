#include "Sim_PackMonitor.h"

static uint16 Sim_Current01A;
static uint8  Sim_CorruptPec;
static uint8  Sim_NoResponse;

void SimPackMon_Reset(void)
{
    Sim_Current01A = 100u;                     /* 10.0 A */
    Sim_CorruptPec = 0u;
    Sim_NoResponse = 0u;
}

void SimPackMon_SetCurrent01A(uint16 Current01A)  { Sim_Current01A = Current01A; }
void SimPackMon_SetCorruptPec(uint8 Enable)       { Sim_CorruptPec = Enable; }
void SimPackMon_SetNoResponse(uint8 Enable)       { Sim_NoResponse = Enable; }

Std_ReturnType SimPackMon_Transfer(const uint8 *Tx, uint8 *Rx)
{
    if (Sim_NoResponse != 0u) {
        return E_NOT_OK;                       /* SPI sequence failed / timeout */
    }
    if (Cdd_Frame_CheckRequest(Tx) != E_OK) {
        return E_NOT_OK;                       /* wrong PEC: the chip ignores the request */
    }
    if (Tx[0] != PACKMON_CMD_READ_CURRENT) {
        return E_NOT_OK;
    }

    Cdd_Frame_BuildAnswer(Rx, Sim_Current01A);
    if (Sim_CorruptPec != 0u) {
        Rx[7] ^= 0xFFu;
    }
    return E_OK;
}
