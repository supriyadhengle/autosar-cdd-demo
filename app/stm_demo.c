#include <stdio.h>
#include "Stm.h"

static const char *Name(Stm_StateType s)
{
    switch (s) {
        case STM_STATE_IDLE:       return "IDLE";
        case STM_STATE_READY:      return "READY";
        case STM_STATE_TX_PENDING: return "TX_PENDING";
        case STM_STATE_RX_DONE:    return "RX_DONE";
        default:                   return "ERROR";
    }
}

static void Show(const char *what, Std_ReturnType r)
{
    printf("%-34s -> %-3s  state=%s\n", what, (r == E_OK) ? "OK" : "REJ", Name(Stm_GetState()));
}

int main(void)
{
    const uint8 req[2]  = { 0x10u, 0x20u };
    const uint8 good[3] = { 0x01u, 0x02u, 0x03u };   /* 0x01 ^ 0x02 = 0x03 */
    const uint8 bad[3]  = { 0x01u, 0x02u, 0x7Fu };
    uint8 i;

    printf("STM demo\n\n");
    Show("Stm_TxReq before start", Stm_TxReq(req, 2u));
    Show("Stm_Start", Stm_Start());
    Show("Stm_TxReq", Stm_TxReq(req, 2u));
    Show("Stm_RxProcess (valid answer)", Stm_RxProcess(good, 3u));
    Show("Stm_Finish", Stm_Finish());

    printf("\n-- second exchange: wrong checksum --\n");
    Show("Stm_Start", Stm_Start());
    Show("Stm_TxReq", Stm_TxReq(req, 2u));
    Show("Stm_RxProcess (bad checksum)", Stm_RxProcess(bad, 3u));
    Show("Stm_Finish (recover)", Stm_Finish());

    printf("\n-- third exchange: no answer --\n");
    Show("Stm_Start", Stm_Start());
    Show("Stm_TxReq", Stm_TxReq(req, 2u));
    for (i = 0u; i < STM_RX_TIMEOUT_TICKS; i++) {
        Show("Stm_RxProcess (no data, tick)", Stm_RxProcess(0, 0u));
    }
    Show("Stm_Finish (recover)", Stm_Finish());
    return 0;
}
