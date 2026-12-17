/* Event-based overcurrent monitor for the Relay Box, built as a state machine (STM).
 *
 * The current is measured by the pack monitor chip over its own SPI sequence.
 *
 * Scenario: the pack current at the Relay Box is suspected to be too high (event, e.g. an alert
 * from the current sensor). The STM measures it, confirms it with a second sample, and then
 * requests the safe state: the Relay Box must open the relays. The request is a latched flag
 * (Cdd_OcStm_IsSafeStateRequested) that the Relay Box driver reads. Opening a relay under load
 * is a real safety decision, so the flag stays set until Cdd_OcStm_Reset after diagnosis.
 *
 * This module is separate from Cdd_CellMon on purpose:
 *  - it is triggered by an EVENT (for example an alert pin or an ADC threshold interrupt),
 *    while the cell monitor reads cyclically;
 *  - it has its own safety goal, its own safe state and its own SPI sequence, so a problem
 *    in the cell-voltage path cannot block or delay it (freedom from interference).
 *
 * Flow of one run:   StartStm -> StartState -> Tx_req -> Rx_Process -> FinishStm
 * Every step is an event that SetState turns into a new state using the transition table.
 */
#ifndef CDD_OCSTM_H
#define CDD_OCSTM_H

#include "Std_Types.h"

#define CDD_OCSTM_MODULE_ID           0xF002u
#define CDD_OCSTM_INSTANCE_ID         0u

/* Configuration (generated on a real project) */
#define CDD_OCSTM_LIMIT_01A           3000u   /* overcurrent limit: 300.0 A, unit 0.1 A */
#define CDD_OCSTM_MAX_VALID_01A       6000u   /* above this the reading is implausible */
#define CDD_OCSTM_CONFIRM_COUNT       2u      /* measurements over the limit before the fault is confirmed */
#define CDD_OCSTM_SPI_TIMEOUT_CYCLES  2u      /* cycles the SPI sequence may stay PENDING */

#define CDD_OCSTM_DEM_E_OVERCURRENT   0xA101u
#define CDD_OCSTM_DEM_E_MEASUREMENT   0xA102u

typedef enum {
    CDD_OCSTM_IDLE = 0,        /* waiting for an event */
    CDD_OCSTM_START,           /* run has started, counters cleared */
    CDD_OCSTM_WAIT_RX,         /* request sent, waiting for the answer */
    CDD_OCSTM_OVERCURRENT,     /* confirmed overcurrent: safe state requested (latched) */
    CDD_OCSTM_ERROR            /* measurement not possible: safe state requested (latched) */
} Cdd_OcStm_StateType;

typedef enum {
    CDD_OCSTM_EV_NONE = 0,
    CDD_OCSTM_EV_START,             /* trigger, e.g. alert pin */
    CDD_OCSTM_EV_TX_REQ,            /* send the measurement request */
    CDD_OCSTM_EV_TX_FAIL,           /* request could not be started */
    CDD_OCSTM_EV_REMEASURE,         /* first value over the limit: measure again */
    CDD_OCSTM_EV_NO_LIMIT,          /* value is below the limit: false alarm */
    CDD_OCSTM_EV_LIMIT_CONFIRMED,   /* value over the limit in enough measurements */
    CDD_OCSTM_EV_RX_FAIL,           /* SPI failed, PEC wrong, value not plausible */
    CDD_OCSTM_EV_TIMEOUT,           /* no answer in time */
    CDD_OCSTM_EV_RESET              /* leave a latched state (after diagnosis) */
} Cdd_OcStm_EventType;

void                Cdd_OcStm_Init(void);
Std_ReturnType      Cdd_OcStm_StartStm(void);        /* event entry: call when overcurrent is suspected */
Std_ReturnType      Cdd_OcStm_Reset(void);           /* leave OVERCURRENT or ERROR */
void                Cdd_OcStm_MainFunction(void);    /* fast cyclic function, e.g. 1 ms */

Cdd_OcStm_StateType Cdd_OcStm_GetState(void);
uint8               Cdd_OcStm_IsSafeStateRequested(void);   /* 1 = Relay Box shall open the relays */
Std_ReturnType      Cdd_OcStm_GetLastCurrent(uint16 *Current01A);

#endif /* CDD_OCSTM_H */
