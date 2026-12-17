#include "Cdd_OcStm.h"
#include "CellMonitorChip.h"
#include "Spi.h"
#include "Det.h"
#include "Dem.h"

/* ---- Module data ---- */
static Cdd_OcStm_StateType Stm_State = CDD_OCSTM_IDLE;

#define STM_QUEUE_SIZE 4u
static Cdd_OcStm_EventType Stm_Queue[STM_QUEUE_SIZE];
static uint8 Stm_QHead;
static uint8 Stm_QCount;

/* SPI buffers must stay valid while the sequence runs, so they are static */
static uint8  Stm_TxBuf[CELLMON_FRAME_LEN];
static uint8  Stm_RxBuf[CELLMON_FRAME_LEN];
static uint8  Stm_TxPending;       /* 1 while a started sequence has not been evaluated */
static uint8  Stm_WaitCycles;
static uint8  Stm_OverCount;       /* measurements over the limit in this run */
static uint16 Stm_LastCurrent;
static uint8  Stm_LastValid;
static uint8  Stm_SafeStateRequested;

/* ---- Event queue (on a real ECU, protect it against the interrupt that posts events) ---- */
static Std_ReturnType Stm_PostEvent(Cdd_OcStm_EventType Event)
{
    if (Stm_QCount >= STM_QUEUE_SIZE) {
        return E_NOT_OK;
    }
    Stm_Queue[(Stm_QHead + Stm_QCount) % STM_QUEUE_SIZE] = Event;
    Stm_QCount++;
    return E_OK;
}

static Cdd_OcStm_EventType Stm_GetEvent(void)
{
    Cdd_OcStm_EventType ev = CDD_OCSTM_EV_NONE;
    if (Stm_QCount > 0u) {
        ev = Stm_Queue[Stm_QHead];
        Stm_QHead = (uint8)((Stm_QHead + 1u) % STM_QUEUE_SIZE);
        Stm_QCount--;
    }
    return ev;
}

/* ---- Actions ---- */

/* StartState: a new run begins. Clear the counters, then ask for the first measurement. */
static void Cdd_OcStm_StartState(void)
{
    Stm_OverCount = 0u;
    Stm_TxPending = 0u;
    (void)Stm_PostEvent(CDD_OCSTM_EV_TX_REQ);
}

/* Tx_req: start the SPI sequence for one current measurement (SetupEB + AsyncTransmit). */
static void Cdd_OcStm_Tx_req(void)
{
    Stm_TxBuf[0] = CELLMON_CMD_READ_CURRENT;
    Stm_TxBuf[1] = 0u;
    Stm_TxBuf[2] = 0u;
    Stm_TxBuf[3] = 0u;

    if ((Spi_SetupEB(SPI_CH_OC_TX, Stm_TxBuf, 0, CELLMON_FRAME_LEN) == E_OK) &&
        (Spi_SetupEB(SPI_CH_OC_RX, 0, Stm_RxBuf, CELLMON_FRAME_LEN) == E_OK) &&
        (Spi_AsyncTransmit(SPI_SEQ_OC) == E_OK)) {
        Stm_TxPending = 1u;
        Stm_WaitCycles = 0u;
    } else {
        (void)Stm_PostEvent(CDD_OCSTM_EV_TX_FAIL);
    }
}

/* Remeasure: the first value was over the limit. Do not trust a single sample. */
static void Cdd_OcStm_Remeasure(void)
{
    (void)Stm_PostEvent(CDD_OCSTM_EV_TX_REQ);
}

/* Rx_Process: look at the answer and turn it into an event. Called from MainFunction while WAIT_RX. */
static void Cdd_OcStm_Rx_Process(void)
{
    uint16 value;

    if (Stm_TxPending == 0u) {
        return;
    }

    switch (Spi_GetSequenceResult(SPI_SEQ_OC)) {
    case SPI_SEQ_PENDING:
        Stm_WaitCycles++;
        if (Stm_WaitCycles >= CDD_OCSTM_SPI_TIMEOUT_CYCLES) {
            (void)Spi_Cancel(SPI_SEQ_OC);
            Stm_TxPending = 0u;
            (void)Stm_PostEvent(CDD_OCSTM_EV_TIMEOUT);
        }
        break;

    case SPI_SEQ_OK:
        Stm_TxPending = 0u;
        value = (uint16)(((uint16)Stm_RxBuf[1] << 8) | Stm_RxBuf[2]);
        if ((CellMon_Crc8(Stm_RxBuf, 3u) != Stm_RxBuf[3]) || (Stm_RxBuf[0] != 0x00u) ||
            (value > CDD_OCSTM_MAX_VALID_01A)) {
            (void)Stm_PostEvent(CDD_OCSTM_EV_RX_FAIL);
        } else {
            Stm_LastCurrent = value;
            Stm_LastValid = 1u;
            if (value > CDD_OCSTM_LIMIT_01A) {
                Stm_OverCount++;
                (void)Stm_PostEvent((Stm_OverCount >= CDD_OCSTM_CONFIRM_COUNT) ?
                                    CDD_OCSTM_EV_LIMIT_CONFIRMED : CDD_OCSTM_EV_REMEASURE);
            } else {
                (void)Stm_PostEvent(CDD_OCSTM_EV_NO_LIMIT);
            }
        }
        break;

    default:                                       /* SPI_SEQ_FAILED or SPI_SEQ_CANCELED */
        Stm_TxPending = 0u;
        (void)Stm_PostEvent(CDD_OCSTM_EV_RX_FAIL);
        break;
    }
}

/* FinishStm: the run ended without a fault. Report the result and go back to waiting. */
static void Cdd_OcStm_FinishStm(void)
{
    Stm_OverCount = 0u;
    Dem_ReportErrorStatus(CDD_OCSTM_DEM_E_OVERCURRENT, DEM_EVENT_STATUS_PASSED);
}

static void Cdd_OcStm_EnterOvercurrent(void)
{
    Stm_SafeStateRequested = 1u;                   /* e.g. the application opens the relay */
    Dem_ReportErrorStatus(CDD_OCSTM_DEM_E_OVERCURRENT, DEM_EVENT_STATUS_FAILED);
}

static void Cdd_OcStm_EnterError(void)
{
    Stm_SafeStateRequested = 1u;                   /* cannot prove the current is safe */
    Dem_ReportErrorStatus(CDD_OCSTM_DEM_E_MEASUREMENT, DEM_EVENT_STATUS_FAILED);
}

static void Cdd_OcStm_ClearLatch(void)
{
    Stm_SafeStateRequested = 0u;
    Stm_OverCount = 0u;
    Stm_TxPending = 0u;
}

/* ---- Transition table: (state, event) -> next state + action ---- */
typedef struct {
    Cdd_OcStm_StateType from;
    Cdd_OcStm_EventType event;
    Cdd_OcStm_StateType to;
    void (*action)(void);
} Stm_TransitionType;

static const Stm_TransitionType Stm_Table[] = {
    { CDD_OCSTM_IDLE,        CDD_OCSTM_EV_START,           CDD_OCSTM_START,       Cdd_OcStm_StartState      },
    { CDD_OCSTM_START,       CDD_OCSTM_EV_TX_REQ,          CDD_OCSTM_WAIT_RX,     Cdd_OcStm_Tx_req          },
    { CDD_OCSTM_WAIT_RX,     CDD_OCSTM_EV_TX_FAIL,         CDD_OCSTM_ERROR,       Cdd_OcStm_EnterError      },
    { CDD_OCSTM_WAIT_RX,     CDD_OCSTM_EV_REMEASURE,       CDD_OCSTM_START,       Cdd_OcStm_Remeasure       },
    { CDD_OCSTM_WAIT_RX,     CDD_OCSTM_EV_NO_LIMIT,        CDD_OCSTM_IDLE,        Cdd_OcStm_FinishStm       },
    { CDD_OCSTM_WAIT_RX,     CDD_OCSTM_EV_LIMIT_CONFIRMED, CDD_OCSTM_OVERCURRENT, Cdd_OcStm_EnterOvercurrent },
    { CDD_OCSTM_WAIT_RX,     CDD_OCSTM_EV_RX_FAIL,         CDD_OCSTM_ERROR,       Cdd_OcStm_EnterError      },
    { CDD_OCSTM_WAIT_RX,     CDD_OCSTM_EV_TIMEOUT,         CDD_OCSTM_ERROR,       Cdd_OcStm_EnterError      },
    { CDD_OCSTM_OVERCURRENT, CDD_OCSTM_EV_RESET,           CDD_OCSTM_IDLE,        Cdd_OcStm_ClearLatch      },
    { CDD_OCSTM_ERROR,       CDD_OCSTM_EV_RESET,           CDD_OCSTM_IDLE,        Cdd_OcStm_ClearLatch      }
};
#define STM_TABLE_SIZE (sizeof(Stm_Table) / sizeof(Stm_Table[0]))

/* SetState: takes one event, finds the transition for the current state, changes the state
 * and runs the action. An event that is not allowed in the current state is reported to Det. */
static void Cdd_OcStm_SetState(Cdd_OcStm_EventType Event)
{
    uint8 i;

    for (i = 0u; i < (uint8)STM_TABLE_SIZE; i++) {
        if ((Stm_Table[i].from == Stm_State) && (Stm_Table[i].event == Event)) {
            Stm_State = Stm_Table[i].to;
            Stm_Table[i].action();
            return;
        }
    }
    Det_ReportError(CDD_OCSTM_MODULE_ID, CDD_OCSTM_INSTANCE_ID, 0x05u, DET_E_INVALID_TRANSITION);
}

/* ---- Public API ---- */
void Cdd_OcStm_Init(void)
{
    Stm_State = CDD_OCSTM_IDLE;
    Stm_QHead = 0u;
    Stm_QCount = 0u;
    Stm_TxPending = 0u;
    Stm_WaitCycles = 0u;
    Stm_OverCount = 0u;
    Stm_LastCurrent = 0u;
    Stm_LastValid = 0u;
    Stm_SafeStateRequested = 0u;
}

/* StartStm: the event entry. Accepted only when the machine is idle. */
Std_ReturnType Cdd_OcStm_StartStm(void)
{
    if (Stm_State != CDD_OCSTM_IDLE) {
        return E_NOT_OK;
    }
    return Stm_PostEvent(CDD_OCSTM_EV_START);
}

Std_ReturnType Cdd_OcStm_Reset(void)
{
    if ((Stm_State != CDD_OCSTM_OVERCURRENT) && (Stm_State != CDD_OCSTM_ERROR)) {
        return E_NOT_OK;
    }
    return Stm_PostEvent(CDD_OCSTM_EV_RESET);
}

void Cdd_OcStm_MainFunction(void)
{
    Cdd_OcStm_EventType ev;
    uint8 guard;

    if (Stm_State == CDD_OCSTM_WAIT_RX) {
        Cdd_OcStm_Rx_Process();                    /* first look at the answer of the last call */
    }
    /* Then handle all queued events. The bound makes sure one call cannot run for too long. */
    for (guard = 0u; guard < 8u; guard++) {
        ev = Stm_GetEvent();
        if (ev == CDD_OCSTM_EV_NONE) {
            break;
        }
        Cdd_OcStm_SetState(ev);
    }
}

Cdd_OcStm_StateType Cdd_OcStm_GetState(void)
{
    return Stm_State;
}

uint8 Cdd_OcStm_IsSafeStateRequested(void)
{
    return Stm_SafeStateRequested;
}

Std_ReturnType Cdd_OcStm_GetLastCurrent(uint16 *Current01A)
{
    if ((Current01A == 0) || (Stm_LastValid == 0u)) {
        return E_NOT_OK;
    }
    *Current01A = Stm_LastCurrent;
    return E_OK;
}
