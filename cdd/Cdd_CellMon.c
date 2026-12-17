#include "Cdd_CellMon.h"
#include "Spi.h"
#include "Det.h"
#include "Dem.h"

/* ---- Module-internal data ---- */
static Cdd_CellMon_StateType Cdd_State = CDD_CELLMON_UNINIT;
static uint16 Cdd_CellMv[CELLMON_NUM_CELLS];       /* last complete, valid data set */
static uint8  Cdd_CellFlags[CELLMON_NUM_CELLS];
static uint8  Cdd_DataValid;                        /* 1 after the first complete data set */
static uint8  Cdd_ErrorCounter;

/* Transfer in progress. The SPI buffers MUST be static: the driver reads/writes them after
 * Spi_AsyncTransmit has returned, so they must stay valid until the sequence has finished. */
static uint8  Cdd_TxBuf[CELLMON_FRAME_LEN];
static uint8  Cdd_RxBuf[CELLMON_FRAME_LEN];
static uint8  Cdd_Pending;                          /* 1 while a sequence has been started */
static uint8  Cdd_WaitCycles;                       /* cycles the sequence has been PENDING */
static uint8  Cdd_CurCell;                          /* cell being read now */
static uint16 Cdd_NewMv[CELLMON_NUM_CELLS];         /* data set being collected */

/* ---- Internal: start the transfer for one cell (SetupEB + AsyncTransmit) ---- */
static Std_ReturnType Cdd_StartTransfer(uint8 Cell)
{
    Cdd_TxBuf[0] = CELLMON_CMD_READ;
    Cdd_TxBuf[1] = Cell;
    Cdd_TxBuf[2] = 0u;
    Cdd_TxBuf[3] = 0u;

    /* Transmit channel: data comes from Cdd_TxBuf, nothing is received */
    if (Spi_SetupEB(SPI_CH_CELLMON_TX, Cdd_TxBuf, 0, CELLMON_FRAME_LEN) != E_OK) {
        return E_NOT_OK;
    }
    /* Receive channel: nothing is sent, the answer is stored in Cdd_RxBuf */
    if (Spi_SetupEB(SPI_CH_CELLMON_RX, 0, Cdd_RxBuf, CELLMON_FRAME_LEN) != E_OK) {
        return E_NOT_OK;
    }
    return Spi_AsyncTransmit(SPI_SEQ_CELLMON);
}

/* ---- Internal: check the answer in Cdd_RxBuf ---- */
static Std_ReturnType Cdd_EvaluateFrame(uint16 *VoltageMv)
{
    uint16 mv;

    /* Data integrity: is the CRC correct? */
    if (CellMon_Crc8(Cdd_RxBuf, 3u) != Cdd_RxBuf[3]) {
        return E_NOT_OK;
    }
    /* Chip status: does the chip report an internal fault? */
    if (Cdd_RxBuf[0] != 0x00u) {
        return E_NOT_OK;
    }
    /* Plausibility: is the value inside the physically possible range? */
    mv = (uint16)(((uint16)Cdd_RxBuf[1] << 8) | Cdd_RxBuf[2]);
    if ((mv < CDD_CELLMON_MIN_VALID_MV) || (mv > CDD_CELLMON_MAX_VALID_MV)) {
        return E_NOT_OK;
    }
    *VoltageMv = mv;
    return E_OK;
}

/* ---- Internal: a transfer failed. Debounce, then go to safe state ---- */
static void Cdd_RegisterError(void)
{
    Cdd_Pending = 0u;
    Cdd_CurCell = 0u;                              /* start a new data set */
    Cdd_ErrorCounter++;
    if (Cdd_ErrorCounter >= CDD_CELLMON_ERROR_DEBOUNCE) {
        Dem_ReportErrorStatus(CDD_CELLMON_DEM_E_COMM, DEM_EVENT_STATUS_FAILED);
        Cdd_State = CDD_CELLMON_SAFE_STATE;        /* old values are no longer trusted */
    }
}

/* ---- Internal: all cells of one data set are read: take them over together ---- */
static void Cdd_CommitDataSet(void)
{
    uint8 cell;

    for (cell = 0u; cell < CELLMON_NUM_CELLS; cell++) {
        Cdd_CellMv[cell] = Cdd_NewMv[cell];
        Cdd_CellFlags[cell] = 0u;
        if (Cdd_NewMv[cell] < CDD_CELLMON_UNDERVOLTAGE_MV) {
            Cdd_CellFlags[cell] |= CDD_CELLMON_FLAG_UNDERVOLTAGE;
        }
        if (Cdd_NewMv[cell] > CDD_CELLMON_OVERVOLTAGE_MV) {
            Cdd_CellFlags[cell] |= CDD_CELLMON_FLAG_OVERVOLTAGE;
        }
    }
    Cdd_DataValid = 1u;
    if (Cdd_ErrorCounter != 0u) {
        Cdd_ErrorCounter = 0u;
        Dem_ReportErrorStatus(CDD_CELLMON_DEM_E_COMM, DEM_EVENT_STATUS_PASSED);
    }
}

/* ---- Internal: look at the running sequence ---- */
static void Cdd_CollectResult(void)
{
    uint16 mv = 0u;

    switch (Spi_GetSequenceResult(SPI_SEQ_CELLMON)) {
    case SPI_SEQ_PENDING:
        Cdd_WaitCycles++;
        if (Cdd_WaitCycles >= CDD_CELLMON_SPI_TIMEOUT_CYCLES) {
            (void)Spi_Cancel(SPI_SEQ_CELLMON);     /* free the sequence, then count an error */
            Cdd_RegisterError();
        }
        break;

    case SPI_SEQ_OK:
        if (Cdd_EvaluateFrame(&mv) == E_OK) {
            Cdd_NewMv[Cdd_CurCell] = mv;
            Cdd_Pending = 0u;
            Cdd_CurCell++;
            if (Cdd_CurCell >= CELLMON_NUM_CELLS) {
                Cdd_CommitDataSet();
                Cdd_CurCell = 0u;
            }
        } else {
            Cdd_RegisterError();
        }
        break;

    default:                                       /* SPI_SEQ_FAILED or SPI_SEQ_CANCELED */
        Cdd_RegisterError();
        break;
    }
}

void Cdd_CellMon_Init(void)
{
    uint8 i;
    for (i = 0u; i < CELLMON_NUM_CELLS; i++) {
        Cdd_CellMv[i] = 0u;
        Cdd_CellFlags[i] = 0u;
        Cdd_NewMv[i] = 0u;
    }
    Cdd_DataValid = 0u;
    Cdd_ErrorCounter = 0u;
    Cdd_Pending = 0u;
    Cdd_WaitCycles = 0u;
    Cdd_CurCell = 0u;
    Cdd_State = CDD_CELLMON_RUNNING;
}

/* Cyclic function. Each call first looks at the sequence started in the previous call, then
 * starts the next one. So one cell is read per cycle and a full data set needs several cycles. */
void Cdd_CellMon_MainFunction(void)
{
    if (Cdd_State == CDD_CELLMON_UNINIT) {
        Det_ReportError(CDD_CELLMON_MODULE_ID, CDD_CELLMON_INSTANCE_ID,
                        CDD_CELLMON_SID_MAINFUNCTION, DET_E_UNINIT);
        return;
    }
    if (Cdd_State == CDD_CELLMON_SAFE_STATE) {
        return;                                    /* stay in safe state until re-initialised */
    }

    if (Cdd_Pending != 0u) {
        Cdd_CollectResult();
    }

    if ((Cdd_State == CDD_CELLMON_RUNNING) && (Cdd_Pending == 0u)) {
        if (Cdd_StartTransfer(Cdd_CurCell) == E_OK) {
            Cdd_Pending = 1u;
            Cdd_WaitCycles = 0u;
        } else {
            Cdd_RegisterError();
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
    if ((Cdd_State == CDD_CELLMON_SAFE_STATE) || (Cdd_DataValid == 0u)) {
        return E_NOT_OK;                           /* never hand out values we do not trust */
    }
    *VoltageMv = Cdd_CellMv[Cell];
    return E_OK;
}

Std_ReturnType Cdd_CellMon_GetCellStatus(uint8 Cell, uint8 *Flags)
{
    if ((Cdd_State != CDD_CELLMON_RUNNING) || (Cdd_DataValid == 0u) ||
        (Flags == 0) || (Cell >= CELLMON_NUM_CELLS)) {
        return E_NOT_OK;
    }
    *Flags = Cdd_CellFlags[Cell];
    return E_OK;
}

Cdd_CellMon_StateType Cdd_CellMon_GetState(void)
{
    return Cdd_State;
}

uint8 Cdd_CellMon_GetErrorCounter(void)
{
    return Cdd_ErrorCounter;
}
