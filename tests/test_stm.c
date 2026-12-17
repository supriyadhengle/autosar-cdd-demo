#include <stdio.h>
#include "Stm.h"

static int Failures = 0;

#define CHECK(cond, name) do { \
    if (cond) { printf("PASS  %s\n", name); } \
    else      { printf("FAIL  %s\n", name); Failures++; } \
} while (0)

static const uint8 Req[2]  = { 0x10u, 0x20u };
static const uint8 Good[3] = { 0x01u, 0x02u, 0x03u };
static const uint8 Bad[3]  = { 0x01u, 0x02u, 0x7Fu };

/* Bring the machine back to IDLE whatever state the previous test left */
static void ResetToIdle(void)
{
    (void)Stm_Finish();
}

int main(void)
{
    uint8 out[STM_MAX_DATA_LEN];
    uint8 len = 0u;
    uint8 i;

    CHECK(Stm_GetState() == STM_STATE_IDLE, "initial state is IDLE");
    CHECK(Stm_TxReq(Req, 2u) == E_NOT_OK && Stm_GetState() == STM_STATE_IDLE, "TxReq in IDLE rejected");
    CHECK(Stm_Finish() == E_NOT_OK, "Finish in IDLE rejected");
    CHECK(Stm_RxProcess(Good, 3u) == E_NOT_OK, "RxProcess in IDLE rejected");

    CHECK(Stm_Start() == E_OK && Stm_GetState() == STM_STATE_READY, "Start: IDLE -> READY");
    CHECK(Stm_Start() == E_NOT_OK && Stm_GetState() == STM_STATE_READY, "second Start rejected");
    CHECK(Stm_TxReq(0, 2u) == E_NOT_OK && Stm_GetState() == STM_STATE_READY, "TxReq with NULL rejected");
    CHECK(Stm_TxReq(Req, 0u) == E_NOT_OK, "TxReq with length 0 rejected");
    CHECK(Stm_TxReq(Req, (uint8)(STM_MAX_DATA_LEN + 1u)) == E_NOT_OK, "TxReq with too long data rejected");
    CHECK(Stm_TxReq(Req, 2u) == E_OK && Stm_GetState() == STM_STATE_TX_PENDING, "TxReq: READY -> TX_PENDING");
    CHECK(Stm_TxReq(Req, 2u) == E_NOT_OK, "second TxReq while pending rejected");
    CHECK(Stm_Finish() == E_NOT_OK && Stm_GetState() == STM_STATE_TX_PENDING, "Finish while pending rejected");

    CHECK(Stm_RxProcess(Good, 3u) == E_OK && Stm_GetState() == STM_STATE_RX_DONE, "valid answer: TX_PENDING -> RX_DONE");
    CHECK(Stm_GetRxData(out, &len) == E_OK && len == 3u && out[2] == 0x03u, "answer data can be read");
    CHECK(Stm_Finish() == E_OK && Stm_GetState() == STM_STATE_IDLE, "Finish: RX_DONE -> IDLE");
    CHECK(Stm_GetRxData(out, &len) == E_NOT_OK, "no data after Finish");

    (void)Stm_Start();
    (void)Stm_TxReq(Req, 2u);
    CHECK(Stm_RxProcess(Good, 3u) == E_OK, "exchange 1 done");
    CHECK(Stm_TxReq(Req, 2u) == E_OK && Stm_GetState() == STM_STATE_TX_PENDING, "next TxReq directly from RX_DONE");
    CHECK(Stm_RxProcess(Bad, 3u) == E_NOT_OK && Stm_GetState() == STM_STATE_ERROR, "bad checksum: TX_PENDING -> ERROR");
    CHECK(Stm_TxReq(Req, 2u) == E_NOT_OK, "TxReq in ERROR rejected");
    CHECK(Stm_Finish() == E_OK && Stm_GetState() == STM_STATE_IDLE, "Finish: ERROR -> IDLE");

    (void)Stm_Start();
    (void)Stm_TxReq(Req, 2u);
    CHECK(Stm_RxProcess(Good, 1u) == E_NOT_OK && Stm_GetState() == STM_STATE_ERROR, "too short answer: ERROR");
    ResetToIdle();

    (void)Stm_Start();
    (void)Stm_TxReq(Req, 2u);
    for (i = 0u; i < (uint8)(STM_RX_TIMEOUT_TICKS - 1u); i++) {
        (void)Stm_RxProcess(0, 0u);
    }
    CHECK(Stm_GetState() == STM_STATE_TX_PENDING, "before the last tick: still TX_PENDING");
    (void)Stm_RxProcess(0, 0u);
    CHECK(Stm_GetState() == STM_STATE_ERROR, "timeout: TX_PENDING -> ERROR");
    ResetToIdle();

    (void)Stm_Start();
    CHECK(Stm_Finish() == E_OK && Stm_GetState() == STM_STATE_IDLE, "Finish in READY aborts to IDLE");
    CHECK(Stm_SetState((Stm_EventType)99) == E_NOT_OK, "invalid event rejected");

    printf("\n%s (%d failure%s)\n", (Failures == 0) ? "ALL TESTS PASSED" : "TESTS FAILED",
           Failures, (Failures == 1) ? "" : "s");
    return (Failures == 0) ? 0 : 1;
}
