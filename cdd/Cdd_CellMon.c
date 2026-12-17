#include "Cdd_CellMon.h"
#include "Spi.h"
#include "Det.h"
#include "Dem.h"

/* ---- Module-internal data ---- */
static Cdd_CellMon_StateType Cdd_State = CDD_CELLMON_UNINIT;
static uint16 Cdd_CellMv[CELLMON_NUM_CELLS];
static uint8  Cdd_CellFlags[CELLMON_NUM_CELLS];
static uint8  Cdd_ErrorCounter;

/* ---- Internal: read one cell over SPI and check the answer ---- */
static Std_ReturnType Cdd_ReadCell(uint8 Cell, uint16 *VoltageMv)
{
    uint8 tx[CELLMON_FRAME_LEN] = { CELLMON_CMD_READ, 0u, 0u, 0u };
    uint8 rx[CELLMON_FRAME_LEN] = { 0u, 0u, 0u, 0u };
    uint16 mv;

    tx[1] = Cell;

    /* 1. Transport: did the SPI sequence work? */
    if (Spi_SyncTransmit(SPI_SEQ_CELLMON, tx, rx, CELLMON_FRAME_LEN) != E_OK) {
        return E_NOT_OK;
    }
    /* 2. Data integrity: is the CRC correct? */
    if (CellMon_Crc8(rx, 3u) != rx[3]) {
        return E_NOT_OK;
    }
    /* 3. Chip status: does the chip report an internal fault? */
    if (rx[0] != 0x00u) {
        return E_NOT_OK;
    }
    /* 4. Plausibility: is the value inside the physically possible range? */
    mv = (uint16)(((uint16)rx[1] << 8) | rx[2]);
    if ((mv < CDD_CELLMON_MIN_VALID_MV) || (mv > CDD_CELLMON_MAX_VALID_MV)) {
        return E_NOT_OK;
    }

    *VoltageMv = mv;
    return E_OK;
}

void Cdd_CellMon_Init(void)
{
    uint8 i;
    for (i = 0u; i < CELLMON_NUM_CELLS; i++) {
        Cdd_CellMv[i] = 0u;
        Cdd_CellFlags[i] = 0u;
    }
    Cdd_ErrorCounter = 0u;
    Cdd_State = CDD_CELLMON_RUNNING;
}

/* Cyclic function. Reads all cells; confirms a fault only after several bad cycles (debouncing). */
void Cdd_CellMon_MainFunction(void)
{
    uint8 cell;
    uint8 cycleOk = 1u;
    uint16 newMv[CELLMON_NUM_CELLS];

    if (Cdd_State == CDD_CELLMON_UNINIT) {
        Det_ReportError(CDD_CELLMON_MODULE_ID, CDD_CELLMON_INSTANCE_ID,
                        CDD_CELLMON_SID_MAINFUNCTION, DET_E_UNINIT);
        return;
    }
    if (Cdd_State == CDD_CELLMON_SAFE_STATE) {
        return;                                    /* stay in safe state until re-initialised */
    }

    for (cell = 0u; cell < CELLMON_NUM_CELLS; cell++) {
        if (Cdd_ReadCell(cell, &newMv[cell]) != E_OK) {
            cycleOk = 0u;
            break;
        }
    }

    if (cycleOk != 0u) {
        /* Take over the new values only if the whole cycle was good (consistent data set). */
        for (cell = 0u; cell < CELLMON_NUM_CELLS; cell++) {
            Cdd_CellMv[cell] = newMv[cell];
            Cdd_CellFlags[cell] = 0u;
            if (newMv[cell] < CDD_CELLMON_UNDERVOLTAGE_MV) {
                Cdd_CellFlags[cell] |= CDD_CELLMON_FLAG_UNDERVOLTAGE;
            }
            if (newMv[cell] > CDD_CELLMON_OVERVOLTAGE_MV) {
                Cdd_CellFlags[cell] |= CDD_CELLMON_FLAG_OVERVOLTAGE;
            }
        }
        if (Cdd_ErrorCounter != 0u) {
            Cdd_ErrorCounter = 0u;
            Dem_ReportErrorStatus(CDD_CELLMON_DEM_E_COMM, DEM_EVENT_STATUS_PASSED);
        }
    } else {
        Cdd_ErrorCounter++;
        if (Cdd_ErrorCounter >= CDD_CELLMON_ERROR_DEBOUNCE) {
            Dem_ReportErrorStatus(CDD_CELLMON_DEM_E_COMM, DEM_EVENT_STATUS_FAILED);
            Cdd_State = CDD_CELLMON_SAFE_STATE;    /* old values are no longer trusted */
        }
    }
}

Std_ReturnType Cdd_CellMon_GetCellVoltage(uint8 Cell, uint16 *VoltageMv)
{
    if (Cdd_State == CDD_CELLMON_UNINIT) {
        Det_ReportError(CDD_CELLMON_MODULE_ID, CDD_CELLMON_INSTANCE_ID,
                        CDD_CELLMON_SID_GETCELLVOLTAGE, DET_E_UNINIT);
        return E_NOT_OK;
    }
    if (VoltageMv == 0) {
        Det_ReportError(CDD_CELLMON_MODULE_ID, CDD_CELLMON_INSTANCE_ID,
                        CDD_CELLMON_SID_GETCELLVOLTAGE, DET_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Cell >= CELLMON_NUM_CELLS) {
        Det_ReportError(CDD_CELLMON_MODULE_ID, CDD_CELLMON_INSTANCE_ID,
                        CDD_CELLMON_SID_GETCELLVOLTAGE, DET_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if (Cdd_State == CDD_CELLMON_SAFE_STATE) {
        return E_NOT_OK;                           /* never hand out values we do not trust */
    }
    *VoltageMv = Cdd_CellMv[Cell];
    return E_OK;
}

Std_ReturnType Cdd_CellMon_GetCellStatus(uint8 Cell, uint8 *Flags)
{
    if ((Cdd_State != CDD_CELLMON_RUNNING) || (Flags == 0) || (Cell >= CELLMON_NUM_CELLS)) {
        return E_NOT_OK;
    }
    *Flags = Cdd_CellFlags[Cell];
    return E_OK;
}

Cdd_CellMon_StateType Cdd_CellMon_GetState(void)
{
    return Cdd_State;
}
