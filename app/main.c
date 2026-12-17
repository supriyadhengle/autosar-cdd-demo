/* Demo "application + scheduler". On a real ECU the OS calls the MainFunction and the
 * application software component reads values through the RTE. Here a simple loop plays
 * the OS (10 ms tick) and a plain function plays the application. */
#include <stdio.h>
#include "Cdd_CellMon.h"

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
            printf(" cell%u=  n/a   ", (unsigned)cell);
        }
    }
    printf("\n");
}

int main(void)
{
    unsigned int tick;

    SimChip_Reset();
    Cdd_CellMon_Init();
    printf("AUTOSAR CDD demo: cell monitor over simulated SPI\n\n");

    for (tick = 0u; tick < 14u; tick++) {
        if (tick == 3u) {
            printf("--- inject: cell 2 rises above overvoltage limit ---\n");
            SimChip_SetCellMv(2u, 4300u);
        }
        if (tick == 6u) {
            printf("--- inject: SPI bit errors (CRC wrong) ---\n");
            SimChip_SetCorruptCrc(1u);
        }
        Cdd_CellMon_MainFunction();      /* called by the OS every 10 ms */
        App_Runnable(tick);
    }
    return 0;
}
