/* Small event-driven state machine (STM) for a request/response exchange.
 *
 * Every public function raises an EVENT. Only Stm_SetState() assigns the state variable,
 * using the transition table in Stm.c. An event that is not allowed in the current state is
 * rejected (E_NOT_OK) and the state stays unchanged.
 *
 *   IDLE --START--> READY --TX_REQ--> TX_PENDING --RX_OK--> RX_DONE --FINISH--> IDLE
 *                                          |--RX_BAD / TIMEOUT--> ERROR --FINISH--> IDLE
 */
#ifndef STM_H
#define STM_H

#include "Std_Types.h"

#define STM_MAX_DATA_LEN      8u
#define STM_RX_TIMEOUT_TICKS  3u     /* Stm_RxProcess calls without data before a timeout */

typedef enum {
    STM_STATE_IDLE = 0,
    STM_STATE_READY,
    STM_STATE_TX_PENDING,      /* request sent, waiting for the answer */
    STM_STATE_RX_DONE,         /* valid answer received */
    STM_STATE_ERROR,
    STM_NUM_STATES
} Stm_StateType;

typedef enum {
    STM_EV_START = 0,
    STM_EV_TX_REQ,
    STM_EV_RX_OK,
    STM_EV_RX_BAD,
    STM_EV_TIMEOUT,
    STM_EV_FINISH,
    STM_NUM_EVENTS
} Stm_EventType;

Std_ReturnType Stm_Start(void);                                   /* StartStm   */
Std_ReturnType Stm_TxReq(const uint8 *Data, uint8 Length);        /* Tx_req     */
Std_ReturnType Stm_RxProcess(const uint8 *Data, uint8 Length);    /* Rx_Process */
Std_ReturnType Stm_SetState(Stm_EventType Event);                 /* SetState   */
Std_ReturnType Stm_Finish(void);                                  /* FinishStm  */
Stm_StateType  Stm_GetState(void);                                /* read state */

/* Last valid answer (only meaningful in STM_STATE_RX_DONE) */
Std_ReturnType Stm_GetRxData(uint8 *Data, uint8 *Length);

#endif /* STM_H */
