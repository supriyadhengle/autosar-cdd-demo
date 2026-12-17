#include "Stm.h"

#define NO_TRANSITION  0xFFu

/* Transition table: Stm_Transition[current state][event] = next state, or NO_TRANSITION.
 * Reading it row by row shows exactly what is allowed in each state. */
static const uint8 Stm_Transition[STM_NUM_STATES][STM_NUM_EVENTS] = {
    /*                     START                  TX_REQ                  RX_OK                RX_BAD            TIMEOUT           FINISH */
    /* IDLE       */ { STM_STATE_READY,    NO_TRANSITION,         NO_TRANSITION,     NO_TRANSITION,   NO_TRANSITION,    NO_TRANSITION },
    /* READY      */ { NO_TRANSITION,      STM_STATE_TX_PENDING,  NO_TRANSITION,     NO_TRANSITION,   NO_TRANSITION,    STM_STATE_IDLE },
    /* TX_PENDING */ { NO_TRANSITION,      NO_TRANSITION,         STM_STATE_RX_DONE, STM_STATE_ERROR, STM_STATE_ERROR,  NO_TRANSITION },
    /* RX_DONE    */ { NO_TRANSITION,      STM_STATE_TX_PENDING,  NO_TRANSITION,     NO_TRANSITION,   NO_TRANSITION,    STM_STATE_IDLE },
    /* ERROR      */ { NO_TRANSITION,      NO_TRANSITION,         NO_TRANSITION,     NO_TRANSITION,   NO_TRANSITION,    STM_STATE_IDLE }
};

static Stm_StateType StmState = STM_STATE_IDLE;     /* the ONLY place the state is stored */
static uint8 Stm_TxBuf[STM_MAX_DATA_LEN];
static uint8 Stm_TxLen;
static uint8 Stm_RxBuf[STM_MAX_DATA_LEN];
static uint8 Stm_RxLen;
static uint8 Stm_WaitTicks;

/* The one function that changes StmState. Entry actions of a state are done here. */
Std_ReturnType Stm_SetState(Stm_EventType Event)
{
    uint8 next;

    if ((unsigned int)Event >= (unsigned int)STM_NUM_EVENTS) {
        return E_NOT_OK;
    }
    next = Stm_Transition[StmState][Event];
    if (next == NO_TRANSITION) {
        return E_NOT_OK;                             /* event not allowed here: state unchanged */
    }
    StmState = (Stm_StateType)next;

    if (StmState == STM_STATE_TX_PENDING) {
        Stm_WaitTicks = 0u;                          /* entry action: start waiting for the answer */
    }
    if (StmState == STM_STATE_IDLE) {
        Stm_TxLen = 0u;                              /* entry action: forget old data */
        Stm_RxLen = 0u;
    }
    return E_OK;
}

Std_ReturnType Stm_Start(void)
{
    return Stm_SetState(STM_EV_START);
}

Std_ReturnType Stm_TxReq(const uint8 *Data, uint8 Length)
{
    uint8 i;

    if ((Data == 0) || (Length == 0u) || (Length > STM_MAX_DATA_LEN)) {
        return E_NOT_OK;
    }
    /* Check first whether the event is allowed, so a rejected request leaves the data untouched */
    if (Stm_Transition[StmState][STM_EV_TX_REQ] == NO_TRANSITION) {
        return E_NOT_OK;
    }
    for (i = 0u; i < Length; i++) {
        Stm_TxBuf[i] = Data[i];
    }
    Stm_TxLen = Length;
    /* Here a real module would hand Stm_TxBuf to the SPI/CAN driver. */
    return Stm_SetState(STM_EV_TX_REQ);
}

/* Call with the received data when an answer arrives. Call with Data = NULL and Length = 0
 * every cycle while waiting: after STM_RX_TIMEOUT_TICKS such calls the answer is declared lost. */
Std_ReturnType Stm_RxProcess(const uint8 *Data, uint8 Length)
{
    uint8 i;
    uint8 check = 0u;

    if (StmState != STM_STATE_TX_PENDING) {
        return E_NOT_OK;                             /* nothing was requested */
    }

    if (Data == 0) {
        Stm_WaitTicks++;
        if (Stm_WaitTicks >= STM_RX_TIMEOUT_TICKS) {
            (void)Stm_SetState(STM_EV_TIMEOUT);
        }
        return E_OK;
    }

    /* Valid answer: 1..STM_MAX_DATA_LEN bytes, the last byte is the XOR of the bytes before it */
    if ((Length < 2u) || (Length > STM_MAX_DATA_LEN)) {
        (void)Stm_SetState(STM_EV_RX_BAD);
        return E_NOT_OK;
    }
    for (i = 0u; i < (uint8)(Length - 1u); i++) {
        check ^= Data[i];
    }
    if (check != Data[Length - 1u]) {
        (void)Stm_SetState(STM_EV_RX_BAD);
        return E_NOT_OK;
    }
    for (i = 0u; i < Length; i++) {
        Stm_RxBuf[i] = Data[i];
    }
    Stm_RxLen = Length;
    return Stm_SetState(STM_EV_RX_OK);
}

Std_ReturnType Stm_Finish(void)
{
    return Stm_SetState(STM_EV_FINISH);
}

Stm_StateType Stm_GetState(void)
{
    return StmState;
}

Std_ReturnType Stm_GetRxData(uint8 *Data, uint8 *Length)
{
    uint8 i;

    if ((StmState != STM_STATE_RX_DONE) || (Data == 0) || (Length == 0)) {
        return E_NOT_OK;
    }
    for (i = 0u; i < Stm_RxLen; i++) {
        Data[i] = Stm_RxBuf[i];
    }
    *Length = Stm_RxLen;
    return E_OK;
}
