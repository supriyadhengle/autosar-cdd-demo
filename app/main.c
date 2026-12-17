/* Demo "application + scheduler". On a real ECU the OS calls the MainFunction and the
 * application software component reads values through the RTE. Here a simple loop plays
 * the OS (10 ms tick) and a plain function plays the application. */
#include <stdio.h>
#include "Cdd_CellMon.h"
#include "Cdd_OcStm.h"
#include "Spi.h"
#include "Sim_CellMonitor.h"
#include "Sim_PackMonitor.h"

static const char *OcStateName(Cdd_OcStm_StateType s)
{
    switch (s) {
        case CDD_OCSTM_START:       return "START";
        case CDD_OCSTM_WAIT_RX:     return "WAIT_RX";
        case CDD_OCSTM_OVERCURRENT: return "OVERCURRENT";
        case CDD_OCSTM_ERROR:       return "ERROR";
        default:                    return "IDLE";
    }
}

static const char *StateName(Cdd_CellMon_StateType s)
{
    switch (s) {
        case CDD_CELLMON_RUNNING:    return "RUNNING";
        case CDD_CELLMON_SAFE_STATE: return "SAFE_STATE";
        default:                     return "UNINIT";
    }
}

/* "Application SWC": reads all cells and prints them */
static void App_Runnable(unsigned int tick)
{
    uint8 cell;
    uint16 mv;
    uint8 flags;

    printf("t=%3u ms  state=%-10s ", tick * 10u, StateName(Cdd_CellMon_GetState()));
    for (cell = 0u; cell < CELLMON_NUM_CELLS; cell++) {
        if (Cdd_CellMon_GetCellVoltage(cell, &mv) == E_OK) {
            flags = 0u;
            (void)Cdd_CellMon_GetCellStatus(cell, &flags);
            printf(" cell%u=%4umV%s", (unsigned)cell, (unsigned)mv,
                   ((flags & CDD_CELLMON_FLAG_OVERVOLTAGE) != 0u) ? "(OV)" :
                   ((flags & CDD_CELLMON_FLAG_UNDERVOLTAGE) != 0u) ? "(UV)" : "    ");
        } else {
            printf(" cell%u=  n/a     ", (unsigned)cell);
        }
    }
    printf("\n");
}

int main(void)
{
    unsigned int tick;

    SimCellMon_Reset();
    SimPackMon_Reset();
    Spi_Stub_Reset();
    Cdd_CellMon_Init();
    Cdd_OcStm_Init();
    printf("AUTOSAR CDD demo: cell monitor over simulated SPI\n\n");

    for (tick = 0u; tick < 26u; tick++) {
        if (tick == 3u) {
            printf("--- event: alert at the Relay Box, current is 10.0 A (false alarm) ---\n");
            (void)Cdd_OcStm_StartStm();
        }
        if (tick == 6u) {
            printf("--- event: alert at the Relay Box, current is 350.0 A ---\n");
            SimPackMon_SetCurrent01A(3500u);
            (void)Cdd_OcStm_StartStm();
        }
        if (tick == 8u) {
            printf("--- inject: cell 2 rises above overvoltage limit ---\n");
            SimCellMon_SetCellMv(2u, 4300u);
        }
        if (tick == 11u) {
            printf("--- diagnosis done, current is 10.0 A again: reset of the overcurrent STM ---\n");
            SimPackMon_SetCurrent01A(100u);
            (void)Cdd_OcStm_Reset();
        }
        if (tick == 14u) {
            printf("--- inject: SPI bit errors (PEC wrong) ---\n");
            SimCellMon_SetCorruptPec(1u);
        }
        Spi_MainFunction_Handling();     /* "hardware" completes the SPI sequence */
        Cdd_CellMon_MainFunction();      /* called by the OS every 10 ms */
        Cdd_OcStm_MainFunction();        /* event-based STM, also called by the OS */
        App_Runnable(tick);
        printf("          Relay Box overcurrent STM: %-11s relay %s\n", OcStateName(Cdd_OcStm_GetState()),
               (Cdd_OcStm_IsSafeStateRequested() != 0u) ? "OPEN requested" : "closed");
    }
    return 0;
}
