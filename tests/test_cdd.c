/* Minimal unit tests without a framework: each check prints PASS/FAIL, exit code 1 on failure. */
#include <stdio.h>
#include "Cdd_CellMon.h"

extern unsigned int Det_GetErrorCount(void);

static int Failures = 0;

#define CHECK(cond, name) do { \
    if (cond) { printf("PASS  %s\n", name); } \
    else      { printf("FAIL  %s\n", name); Failures++; } \
} while (0)

static void Setup(void)
{
    SimChip_Reset();
    Cdd_CellMon_Init();
}

static void Test_NormalRead(void)
{
    uint16 mv = 0u;
    Setup();
    Cdd_CellMon_MainFunction();
    CHECK(Cdd_CellMon_GetCellVoltage(0u, &mv) == E_OK && mv == 3700u, "normal read returns cell 0 = 3700 mV");
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_RUNNING, "state is RUNNING");
}

static void Test_OvervoltageFlag(void)
{
    uint8 flags = 0u;
    Setup();
    SimChip_SetCellMv(1u, 4300u);
    Cdd_CellMon_MainFunction();
    CHECK(Cdd_CellMon_GetCellStatus(1u, &flags) == E_OK && (flags & CDD_CELLMON_FLAG_OVERVOLTAGE) != 0u,
          "overvoltage flag set for 4300 mV");
}

static void Test_DebounceBeforeSafeState(void)
{
    Setup();
    Cdd_CellMon_MainFunction();
    SimChip_SetCorruptCrc(1u);
    Cdd_CellMon_MainFunction();
    Cdd_CellMon_MainFunction();
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_RUNNING, "2 bad cycles: still RUNNING (debounce)");
    Cdd_CellMon_MainFunction();
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_SAFE_STATE, "3rd bad cycle: SAFE_STATE");
}

static void Test_RecoveryBeforeDebounce(void)
{
    Setup();
    SimChip_SetNoResponse(1u);
    Cdd_CellMon_MainFunction();
    Cdd_CellMon_MainFunction();
    SimChip_SetNoResponse(0u);
    Cdd_CellMon_MainFunction();
    SimChip_SetNoResponse(1u);
    Cdd_CellMon_MainFunction();
    Cdd_CellMon_MainFunction();
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_RUNNING, "counter resets after a good cycle");
}

static void Test_NoValuesInSafeState(void)
{
    uint16 mv = 1234u;
    Setup();
    Cdd_CellMon_MainFunction();
    SimChip_SetNoResponse(1u);
    Cdd_CellMon_MainFunction();
    Cdd_CellMon_MainFunction();
    Cdd_CellMon_MainFunction();
    CHECK(Cdd_CellMon_GetCellVoltage(0u, &mv) == E_NOT_OK, "no voltage returned in SAFE_STATE");
}

static void Test_ImplausibleValue(void)
{
    Setup();
    SimChip_SetCellMv(0u, 100u);                  /* below 2000 mV: not plausible */
    Cdd_CellMon_MainFunction();
    Cdd_CellMon_MainFunction();
    Cdd_CellMon_MainFunction();
    CHECK(Cdd_CellMon_GetState() == CDD_CELLMON_SAFE_STATE, "implausible value leads to SAFE_STATE");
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

int main(void)
{
    Test_NormalRead();
    Test_OvervoltageFlag();
    Test_DebounceBeforeSafeState();
    Test_RecoveryBeforeDebounce();
    Test_NoValuesInSafeState();
    Test_ImplausibleValue();
    Test_DetChecks();
    printf("\n%s (%d failure%s)\n", (Failures == 0) ? "ALL TESTS PASSED" : "TESTS FAILED",
           Failures, (Failures == 1) ? "" : "s");
    return (Failures == 0) ? 0 : 1;
}
