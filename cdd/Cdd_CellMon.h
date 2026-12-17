/* Complex Device Driver (CDD) for a cell-monitor chip, connected via SPI.
 *
 * Why a CDD? AUTOSAR has no standard driver for this chip. A CDD is a custom BSW module
 * that sits next to the standard BSW modules. It may use other BSW modules (here Spi, Det,
 * Dem) and it offers its own API to the application layer (through the RTE on a real ECU).
 */
#ifndef CDD_CELLMON_H
#define CDD_CELLMON_H

#include "Std_Types.h"
#include "Sim_CellMonitor.h"
#include "Cdd_Frame.h"

#define CDD_CELLMON_MODULE_ID      0xF001u
#define CDD_CELLMON_INSTANCE_ID    0u

/* Service IDs for Det_ReportError */
#define CDD_CELLMON_SID_INIT           0x01u
#define CDD_CELLMON_SID_MAINFUNCTION   0x02u
#define CDD_CELLMON_SID_GETCELLVOLTAGE 0x03u
#define CDD_CELLMON_SID_GETSTATE       0x04u

/* Configuration (on a real project these come from the generated configuration) */
#define CDD_CELLMON_ERROR_DEBOUNCE     3u      /* failed transfers in a row before the fault is confirmed */
#define CDD_CELLMON_SPI_TIMEOUT_CYCLES 4u      /* cycles a sequence may stay PENDING before it is canceled.
                                                  Must be longer than the worst wait behind the higher-priority
                                                  overcurrent sequence (2 transfers per run) plus its own transfer. */
#define CDD_CELLMON_MIN_VALID_MV       2000u   /* below or above: reading is implausible */
#define CDD_CELLMON_MAX_VALID_MV       5000u
#define CDD_CELLMON_UNDERVOLTAGE_MV    3000u
#define CDD_CELLMON_OVERVOLTAGE_MV     4250u

/* Dem event */
#define CDD_CELLMON_DEM_E_COMM         0xA001u

typedef enum {
    CDD_CELLMON_UNINIT = 0,
    CDD_CELLMON_RUNNING,
    CDD_CELLMON_SAFE_STATE
} Cdd_CellMon_StateType;

/* Bit flags per cell, returned by Cdd_CellMon_GetCellStatus */
#define CDD_CELLMON_FLAG_UNDERVOLTAGE  0x01u
#define CDD_CELLMON_FLAG_OVERVOLTAGE   0x02u

void           Cdd_CellMon_Init(void);
void           Cdd_CellMon_MainFunction(void);                  /* called cyclically by the scheduler; one cell per cycle */
Std_ReturnType Cdd_CellMon_GetCellVoltage(uint8 Cell, uint16 *VoltageMv);
Std_ReturnType Cdd_CellMon_GetCellStatus(uint8 Cell, uint8 *Flags);
Cdd_CellMon_StateType Cdd_CellMon_GetState(void);
uint8                 Cdd_CellMon_GetErrorCounter(void);   /* for tests and diagnosis */

#endif /* CDD_CELLMON_H */
