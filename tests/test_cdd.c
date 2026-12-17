/* Minimal unit tests without a framework: each check prints PASS/FAIL, exit code 1 on failure.
 * One "tick" = one 10 ms cycle: the SPI driver finishes its transfer, then the CDD runs.
 * The CDD reads one cell per tick, so a full data set of 4 cells needs 5 ticks the first time. */
#include <stdio.h>
#include "Cdd_CellMon.h"
#include "Spi.h"
#include "Cdd_Frame.h"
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
    Cdd_CellMon_Init();
}

static void Run(unsigned int Ticks)
{
    unsigned int i;
    for (i = 0u; i < Ticks; i++) {
        Spi_MainFunction_Handling();
        Cdd_CellMon_MainFunction();
    }
}

static void Test_NoValueBeforeFirstDataSet(void)
{
    uint16 mv = 0u;
    Setup();
    Run(4u);
    CHECK(Cdd_CellMon_GetCellVoltage(0u, &mv) == E_NOT_OK, "no value before the first complete data set");
}

static void Test_NormalRead(void)
{
    uint16 mv = 0u;
    Setup();
    Run(5u);
    CHECK(Cdd_CellMon_GetCellVoltage(0u, &mv) == E_OK && mv == 3700u, "normal read returns cell 0 = 3700 mV");
    CHECK(Cdd_CellMon_GetCellVoltage(3u, &mv) == E_OK && mv == 3715u, "normal read returns cell 3 = 3715 mV");
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_RUNNING, "state is RUNNING");
}

static void Test_SequenceResult(void)
{
    Setup();
    CHECK(Spi_GetSequenceResult(SPI_SEQ_CELLMON) == SPI_SEQ_OK, "initial sequence result is SPI_SEQ_OK");
    Run(1u);                                       /* CDD has started the first transfer */
    CHECK(Spi_GetSequenceResult(SPI_SEQ_CELLMON) == SPI_SEQ_PENDING, "after AsyncTransmit: SPI_SEQ_PENDING");
    Spi_MainFunction_Handling();                   /* driver finishes */
    CHECK(Spi_GetSequenceResult(SPI_SEQ_CELLMON) == SPI_SEQ_OK, "after handling: SPI_SEQ_OK");
}

static void Test_SetupEbRules(void)
{
    uint8 tx[SIM_TX_LEN] = { 0u, 0u, 0u, 0u };
    uint8 rx[SIM_RX_LEN] = { 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u };
    Setup();
    CHECK(Spi_SetupEB(SPI_CH_CELLMON_TX, tx, 0, SIM_TX_LEN) == E_OK, "SetupEB accepts valid channel");
    CHECK(Spi_SetupEB(9u, tx, 0, SIM_TX_LEN) == E_NOT_OK, "SetupEB rejects invalid channel");
    CHECK(Spi_AsyncTransmit(SPI_SEQ_CELLMON) == E_NOT_OK, "AsyncTransmit rejected: RX channel not set up");
    CHECK(Spi_SetupEB(SPI_CH_CELLMON_RX, 0, rx, SIM_RX_LEN) == E_OK, "SetupEB for RX channel");
    CHECK(Spi_AsyncTransmit(SPI_SEQ_CELLMON) == E_OK, "AsyncTransmit accepted when both channels set up");
    CHECK(Spi_SetupEB(SPI_CH_CELLMON_TX, tx, 0, SIM_TX_LEN) == E_NOT_OK, "SetupEB rejected while PENDING");
}

static void Test_OvervoltageFlag(void)
{
    uint8 flags = 0u;
    Setup();
    SimCellMon_SetCellMv(1u, 4300u);
    Run(5u);
    CHECK(Cdd_CellMon_GetCellStatus(1u, &flags) == E_OK && (flags & CDD_CELLMON_FLAG_OVERVOLTAGE) != 0u,
          "overvoltage flag set for 4300 mV");
}

static void Test_DebounceBeforeSafeState(void)
{
    Setup();
    Run(5u);                                       /* good data set, next transfer already started */
    SimCellMon_SetCorruptPec(1u);
    Run(2u);
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_RUNNING, "2 bad transfers: still RUNNING (debounce)");
    Run(1u);
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_SAFE_STATE, "3rd bad transfer: SAFE_STATE");
}

static void Test_RecoveryBeforeDebounce(void)
{
    Setup();
    SimCellMon_SetNoResponse(1u);
    Run(3u);                                       /* 2 failed transfers */
    SimCellMon_SetNoResponse(0u);
    Run(5u);                                       /* a complete good data set resets the counter */
    SimCellMon_SetNoResponse(1u);
    Run(2u);                                       /* a transfer is already running: 2 more failures */
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_RUNNING, "error counter resets after a good data set");
}

static void Test_NoValuesInSafeState(void)
{
    uint16 mv = 1234u;
    Setup();
    Run(5u);
    SimCellMon_SetNoResponse(1u);
    Run(3u);
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_SAFE_STATE, "chip not answering: SAFE_STATE");
    CHECK(Cdd_CellMon_GetCellVoltage(0u, &mv) == E_NOT_OK, "no voltage returned in SAFE_STATE");
}

static void Test_ImplausibleValue(void)
{
    Setup();
    SimCellMon_SetCellMv(0u, 100u);                   /* below 2000 mV: not plausible */
    Run(4u);
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_SAFE_STATE, "implausible value leads to SAFE_STATE");
}

static void Test_SpiTimeout(void)
{
    Setup();
    Spi_Stub_SetBusyCycles(SPI_SEQ_CELLMON, 100u);                  /* driver never finishes in time */
    Run(12u);
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_RUNNING, "timeouts: 2 errors so far, still RUNNING");
    Run(1u);
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_SAFE_STATE, "3rd timeout: SAFE_STATE");
    CHECK(Spi_GetSequenceResult(SPI_SEQ_CELLMON) != SPI_SEQ_PENDING, "timed-out sequence was canceled");
}

static void Test_DetChecks(void)
{
    uint16 mv;
    unsigned int before;
    Setup();
    before = Det_GetErrorCount();
    CHECK(Cdd_CellMon_GetCellVoltage(0u, 0) == E_NOT_OK, "NULL pointer rejected");
    CHECK(Cdd_CellMon_GetCellVoltage(99u, &mv) == E_NOT_OK, "invalid cell index rejected");
    CHECK(Det_GetErrorCount() == before + 2u, "both errors reported to Det");
}

static void Test_FrameFormat(void)
{
    uint8 tx[CDD_FRAME_TX_LEN];
    uint8 rx[CDD_FRAME_RX_LEN];
    uint16 value = 0u;

    CHECK(CDD_FRAME_TX_LEN == 4u && CDD_FRAME_RX_LEN == 8u, "request is 4 bytes, answer is 8 bytes");

    Cdd_Frame_BuildRequest(tx, 0x01u, 2u);
    CHECK(Cdd_Frame_CheckRequest(tx) == E_OK, "request: 2 bytes command + 2 bytes PEC is accepted");
    tx[1] ^= 0x01u;
    CHECK(Cdd_Frame_CheckRequest(tx) == E_NOT_OK, "request: changed command byte is detected by the PEC");

    Cdd_Frame_BuildAnswer(rx, 3705u);
    CHECK(Cdd_Frame_CheckAnswer(rx, &value) == E_OK && value == 3705u, "answer: 6 bytes data + 2 bytes PEC, value read back");
    rx[3] ^= 0x01u;
    CHECK(Cdd_Frame_CheckAnswer(rx, &value) == E_NOT_OK, "answer: changed data byte is detected by the PEC");
    Cdd_Frame_BuildAnswer(rx, 3705u);
    rx[1] = 0x01u;                                 /* status word reports a chip fault ... */
    {
        uint16 pec = Cdd_Frame_Pec16(rx, CDD_FRAME_DATA_LEN);   /* ... with a valid PEC */
        rx[6] = (uint8)(pec >> 8);
        rx[7] = (uint8)(pec & 0xFFu);
    }
    CHECK(Cdd_Frame_CheckAnswer(rx, &value) == E_NOT_OK, "answer: status word not 0 is rejected");
}

static void Test_SpiLengthsAndChipIgnoresBadPec(void)
{
    uint8 tx[CDD_FRAME_TX_LEN];
    uint8 rx[CDD_FRAME_RX_LEN];
    Setup();
    CHECK(Spi_SetupEB(SPI_CH_CELLMON_TX, tx, 0, CDD_FRAME_RX_LEN) == E_NOT_OK, "TX channel rejects the 8-byte length");
    CHECK(Spi_SetupEB(SPI_CH_CELLMON_RX, 0, rx, CDD_FRAME_TX_LEN) == E_NOT_OK, "RX channel rejects the 4-byte length");

    Cdd_Frame_BuildRequest(tx, CELLMON_CMD_READ_CELL, 0u);
    tx[2] ^= 0xFFu;                                /* wrong PEC in the request */
    (void)Spi_SetupEB(SPI_CH_CELLMON_TX, tx, 0, CDD_FRAME_TX_LEN);
    (void)Spi_SetupEB(SPI_CH_CELLMON_RX, 0, rx, CDD_FRAME_RX_LEN);
    (void)Spi_AsyncTransmit(SPI_SEQ_CELLMON);
    Spi_MainFunction_Handling();
    CHECK(Spi_GetSequenceResult(SPI_SEQ_CELLMON) == SPI_SEQ_FAILED, "chip ignores a request with a wrong PEC");
}

int main(void)
{
    Test_NoValueBeforeFirstDataSet();
    Test_NormalRead();
    Test_SequenceResult();
    Test_SetupEbRules();
    Test_OvervoltageFlag();
    Test_DebounceBeforeSafeState();
    Test_RecoveryBeforeDebounce();
    Test_NoValuesInSafeState();
    Test_ImplausibleValue();
    Test_SpiTimeout();
    Test_DetChecks();
    Test_FrameFormat();
    Test_SpiLengthsAndChipIgnoresBadPec();
    printf("\n%s (%d failure%s)\n", (Failures == 0) ? "ALL TESTS PASSED" : "TESTS FAILED",
           Failures, (Failures == 1) ? "" : "s");
    return (Failures == 0) ? 0 : 1;
}
