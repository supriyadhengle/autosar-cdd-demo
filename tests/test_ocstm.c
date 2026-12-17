/* Unit tests for the overcurrent state machine. One tick = SPI driver finishes, then the STM runs. */
#include <stdio.h>
#include "Cdd_OcStm.h"
#include "Cdd_CellMon.h"
#include "Spi.h"
#include "Sim_CellMonitor.h"
#include "Sim_PackMonitor.h"

extern unsigned int Det_GetErrorCount(void);

static int Failures = 0;

#define CHECK(cond, name) do { \
    if (cond) { printf("PASS  %s\n", name); } \
    else      { printf("FAIL  %s\n", name); Failures++; } \
} while (0)

static void Setup(void)
{
    SimCellMon_Reset();
    SimPackMon_Reset();
    Spi_Stub_Reset();
    Cdd_OcStm_Init();
}

static void Run(unsigned int Ticks)
{
    unsigned int i;
    for (i = 0u; i < Ticks; i++) {
        Spi_MainFunction_Handling();
        Cdd_OcStm_MainFunction();
    }
}

static void Test_InitAndNoTrigger(void)
{
    Setup();
    Run(5u);
    CHECK(Cdd_OcStm_GetState() == CDD_OCSTM_IDLE, "no event: stays IDLE");
    CHECK(Cdd_OcStm_IsSafeStateRequested() == 0u, "no safe state request");
}

static void Test_FalseAlarm(void)
{
    uint16 cur = 0u;
    Setup();
    CHECK(Cdd_OcStm_StartStm() == E_OK, "StartStm accepted in IDLE");
    Run(1u);
    CHECK(Cdd_OcStm_GetState() == CDD_OCSTM_WAIT_RX, "after start: WAIT_RX");
    Run(1u);
    CHECK(Cdd_OcStm_GetState() == CDD_OCSTM_IDLE, "current 10.0 A: back to IDLE");
    CHECK(Cdd_OcStm_GetLastCurrent(&cur) == E_OK && cur == 100u, "last current stored (10.0 A)");
    CHECK(Cdd_OcStm_IsSafeStateRequested() == 0u, "no safe state request on false alarm");
}

static void Test_ConfirmedOvercurrent(void)
{
    Setup();
    SimPackMon_SetCurrent01A(3500u);                  /* 350.0 A */
    (void)Cdd_OcStm_StartStm();
    Run(2u);
    CHECK(Cdd_OcStm_GetState() == CDD_OCSTM_WAIT_RX, "first value over limit: measures again");
    CHECK(Cdd_OcStm_IsSafeStateRequested() == 0u, "one sample is not enough for a safe state request");
    Run(1u);
    CHECK(Cdd_OcStm_GetState() == CDD_OCSTM_OVERCURRENT, "second value over limit: OVERCURRENT");
    CHECK(Cdd_OcStm_IsSafeStateRequested() == 1u, "safe state requested");
}

static void Test_TransientPeak(void)
{
    Setup();
    SimPackMon_SetCurrent01A(3500u);
    (void)Cdd_OcStm_StartStm();
    Run(2u);                                       /* first sample over the limit */
    SimPackMon_SetCurrent01A(100u);                   /* peak is gone */
    Run(1u);
    CHECK(Cdd_OcStm_GetState() == CDD_OCSTM_IDLE, "transient peak: no fault, back to IDLE");
}

static void Test_SpiFailure(void)
{
    Setup();
    SimPackMon_SetNoResponse(1u);
    (void)Cdd_OcStm_StartStm();
    Run(2u);
    CHECK(Cdd_OcStm_GetState() == CDD_OCSTM_ERROR, "SPI failure: ERROR");
    CHECK(Cdd_OcStm_IsSafeStateRequested() == 1u, "SPI failure: safe state requested");
}

static void Test_PecFailure(void)
{
    Setup();
    SimPackMon_SetCorruptPec(1u);
    (void)Cdd_OcStm_StartStm();
    Run(2u);
    CHECK(Cdd_OcStm_GetState() == CDD_OCSTM_ERROR, "wrong PEC: ERROR");
}

static void Test_ImplausibleValue(void)
{
    Setup();
    SimPackMon_SetCurrent01A(9000u);                  /* above the possible maximum */
    (void)Cdd_OcStm_StartStm();
    Run(2u);
    CHECK(Cdd_OcStm_GetState() == CDD_OCSTM_ERROR, "implausible value: ERROR, not OVERCURRENT");
}

static void Test_Timeout(void)
{
    Setup();
    Spi_Stub_SetBusyCycles(SPI_SEQ_OC, 100u);
    (void)Cdd_OcStm_StartStm();
    Run(2u);
    CHECK(Cdd_OcStm_GetState() == CDD_OCSTM_WAIT_RX, "waiting: not yet timed out");
    Run(1u);
    CHECK(Cdd_OcStm_GetState() == CDD_OCSTM_ERROR, "timeout: ERROR");
    CHECK(Spi_GetSequenceResult(SPI_SEQ_OC) != SPI_SEQ_PENDING, "timed-out sequence was canceled");
}

static void Test_StartRulesAndReset(void)
{
    Setup();
    SimPackMon_SetCurrent01A(3500u);
    (void)Cdd_OcStm_StartStm();
    Run(1u);
    CHECK(Cdd_OcStm_StartStm() == E_NOT_OK, "StartStm rejected while a run is active");
    Run(2u);
    CHECK(Cdd_OcStm_StartStm() == E_NOT_OK, "StartStm rejected in OVERCURRENT (latched)");
    SimPackMon_SetCurrent01A(100u);
    CHECK(Cdd_OcStm_Reset() == E_OK, "Reset accepted in OVERCURRENT");
    Run(1u);
    CHECK(Cdd_OcStm_GetState() == CDD_OCSTM_IDLE && Cdd_OcStm_IsSafeStateRequested() == 0u,
          "after Reset: IDLE, safe state request cleared");
    CHECK(Cdd_OcStm_Reset() == E_NOT_OK, "Reset rejected in IDLE");
}

static void Test_EventQueueAndTable(void)
{
    unsigned int before;
    Setup();
    before = Det_GetErrorCount();
    Run(3u);
    CHECK(Det_GetErrorCount() == before, "no Det error without events");
}

/* Both modules use the same SPI bus: the overcurrent request must be served first. */
static void Test_BusPriority(void)
{
    Setup();
    Cdd_CellMon_Init();
    (void)Cdd_OcStm_StartStm();
    Cdd_CellMon_MainFunction();                    /* starts cell sequence */
    Cdd_OcStm_MainFunction();                      /* starts overcurrent sequence */
    CHECK(Spi_GetSequenceResult(SPI_SEQ_CELLMON) == SPI_SEQ_PENDING &&
          Spi_GetSequenceResult(SPI_SEQ_OC) == SPI_SEQ_PENDING, "both sequences pending");
    Spi_MainFunction_Handling();
    CHECK(Spi_GetSequenceResult(SPI_SEQ_OC) == SPI_SEQ_OK, "overcurrent sequence served first");
    CHECK(Spi_GetSequenceResult(SPI_SEQ_CELLMON) == SPI_SEQ_PENDING, "cell sequence waits one cycle");
    Spi_MainFunction_Handling();
    CHECK(Spi_GetSequenceResult(SPI_SEQ_CELLMON) == SPI_SEQ_OK, "cell sequence served next");
}

/* The overcurrent run has bus priority. The cell monitor must wait for it without counting an error. */
static void Test_CellMonitorNotStarved(void)
{
    uint16 mv = 0u;
    uint8 maxErrors = 0u;
    unsigned int i;
    Setup();
    Cdd_CellMon_Init();
    SimPackMon_SetCurrent01A(3500u);
    (void)Cdd_OcStm_StartStm();
    for (i = 0u; i < 12u; i++) {
        Spi_MainFunction_Handling();
        Cdd_CellMon_MainFunction();
        Cdd_OcStm_MainFunction();
        if (Cdd_CellMon_GetErrorCounter() > maxErrors) {
            maxErrors = Cdd_CellMon_GetErrorCounter();
        }
    }
    CHECK(Cdd_OcStm_GetState() == CDD_OCSTM_OVERCURRENT, "overcurrent confirmed while cell monitor runs");
    CHECK(maxErrors == 0u, "cell monitor never counted an error while waiting for the bus");
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_RUNNING, "cell monitor still RUNNING");
    CHECK(Cdd_CellMon_GetCellVoltage(0u, &mv) == E_OK, "cell monitor delivers values again");
}

/* Two chips, two sequences: a dead pack monitor must not disturb the cell monitoring. */
static void Test_ChipsAreIndependent(void)
{
    uint16 mv = 0u;
    unsigned int i;
    Setup();
    Cdd_CellMon_Init();
    SimPackMon_SetNoResponse(1u);                     /* pack monitor does not answer */
    (void)Cdd_OcStm_StartStm();
    for (i = 0u; i < 12u; i++) {
        Spi_MainFunction_Handling();
        Cdd_CellMon_MainFunction();
        Cdd_OcStm_MainFunction();
    }
    CHECK(Cdd_OcStm_GetState() == CDD_OCSTM_ERROR, "pack monitor failure: overcurrent STM in ERROR");
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_RUNNING, "cell monitor not affected by the pack monitor failure");
    CHECK(Cdd_CellMon_GetCellVoltage(0u, &mv) == E_OK && mv == 3700u, "cell voltages still delivered");
}

int main(void)
{
    Test_InitAndNoTrigger();
    Test_FalseAlarm();
    Test_ConfirmedOvercurrent();
    Test_TransientPeak();
    Test_SpiFailure();
    Test_PecFailure();
    Test_ImplausibleValue();
    Test_Timeout();
    Test_StartRulesAndReset();
    Test_EventQueueAndTable();
    Test_BusPriority();
    Test_CellMonitorNotStarved();
    Test_ChipsAreIndependent();
    printf("\n%s (%d failure%s)\n", (Failures == 0) ? "ALL TESTS PASSED" : "TESTS FAILED",
           Failures, (Failures == 1) ? "" : "s");
    return (Failures == 0) ? 0 : 1;
}
