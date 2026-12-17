# AUTOSAR CDD demo: cell monitoring and Relay Box overcurrent

A small, runnable example of two Complex Device Drivers (CDD) for a battery management system (BMS), written in C.
It compiles on a Mac or on GitHub with a normal C compiler. It is **not** a real AUTOSAR stack:
the BSW modules (Spi, Det, Dem) are simple stubs, and the chips are simulations with fault injection.

| | Cell monitoring (`Cdd_CellMon`) | Overcurrent monitoring (`Cdd_OcStm`) |
| --- | --- | --- |
| Question it answers | What is the voltage of each cell? | Is the pack current at the Relay Box too high? |
| Trigger | Cyclic, every `MainFunction` call | Event (for example an alert), then fast cyclic handling |
| Style | Small cyclic state machine, one cell per call | Table-driven event-based state machine (STM) |
| Chip (simulated) | Cell monitor chip | Pack monitor chip (current) |
| SPI sequence | `SPI_SEQ_CELLMON` (0) | `SPI_SEQ_OC` (1), higher priority on the bus |
| Safe state | `SAFE_STATE`: no values are handed out | `OVERCURRENT` or `ERROR`: relay-open request, latched |
| Leaves safe state | `Cdd_CellMon_Init` again | `Cdd_OcStm_Reset` after diagnosis |
| Dem event | `0xA001` communication | `0xA101` overcurrent, `0xA102` measurement |

Contents: [What a CDD is](#what-a-cdd-is) · [Folder layout](#folder-layout) · [Layers](#layers-in-this-demo) ·
[SPI frames](#spi-frames-shared-by-both-modules) · [Part A: cell monitoring](#part-a-cell-monitoring-cddcdd_cellmonc) ·
[Part B: overcurrent](#part-b-relay-box-overcurrent-monitor-cddcdd_ocstmc) · [Both together](#how-the-two-modules-work-together) ·
[Async SPI path](#the-asynchronous-spi-path) · [Demo run](#the-demo-run) · [Tests](#tests) · [Build](#build-and-run) · [Limits](#what-this-demo-is-not)

## What a CDD is
AUTOSAR defines standard drivers for common hardware. For anything without a standard
(a special cell-monitor chip, a pyro driver, a custom protocol) you write a **Complex Device Driver**.
It is a BSW module that:
- may access hardware, or use other BSW modules such as the SPI driver;
- offers its own API to the application layer (through the RTE on a real ECU);
- is called cyclically by the OS through a `MainFunction`.

## Folder layout
```
app/main.c               demo: plays the OS (10 ms tick) and the application
cdd/Cdd_Frame.c/.h       request and answer frames, PEC (shared by both CDDs)
cdd/Cdd_CellMon.c/.h     CDD 1: cell voltages
cdd/Cdd_OcStm.c/.h       CDD 2: overcurrent state machine for the Relay Box
bsw_stubs/Spi.c/.h       SPI driver stub (async API, two sequences, one bus)
bsw_stubs/Det.c/.h       development error tracer stub
bsw_stubs/Dem.c/.h       diagnostic event manager stub
sim/Sim_CellMonitor.*    simulated cell monitor chip
sim/Sim_PackMonitor.*    simulated pack monitor chip (current)
include/Std_Types.h      simplified AUTOSAR types
tests/                   unit tests (test_cdd.c, test_ocstm.c, test_stm.c)
stm/, app/stm_demo.c     separate generic state machine example (see the end of this file)
.github/workflows/ci.yml build and test on Ubuntu and macOS
```

## Layers in this demo
```
  app/main.c            "Application SWC" + "OS": calls the MainFunctions every 10 ms, reads values
        |
  cdd/Cdd_CellMon.c     CDD 1: reads cells, checks answers, debounces errors, safe state
  cdd/Cdd_OcStm.c       CDD 2: event-based overcurrent STM, relay-open request
  cdd/Cdd_Frame.c       frame building and checking, shared
        |
  bsw_stubs/Spi.c       SPI driver (MCAL on a real ECU): Spi_SetupEB, Spi_AsyncTransmit,
                        Spi_GetSequenceResult, Spi_Cancel, Spi_MainFunction_Handling
        |
  sim/Sim_CellMonitor   simulated cell monitor chip, with fault injection
  sim/Sim_PackMonitor   simulated pack monitor chip, with fault injection
```
Also stubbed: `Det` (development errors, e.g. NULL pointer) and `Dem` (production errors, e.g. communication lost).

## SPI frames (shared by both modules)
The frames are **invented for the demo** but have the usual shape (see `cdd/Cdd_Frame.c`):

```
Request (TX), 4 bytes:   [ command | parameter | PEC high | PEC low ]
                           \_ 2 byte command _/   \_ 2 byte PEC _/    PEC is calculated over the 2 command bytes

Answer (RX), 8 bytes:    [ status (2) | value (2) | reserved (2) | PEC high | PEC low ]
                           \________ 6 byte data ________/          \_ 2 byte PEC _/   PEC over the 6 data bytes
```
- The chip **ignores** a request with a wrong PEC (nothing is answered, the CDD sees a bad answer).
- The CDD **rejects** an answer when the PEC is wrong or the status word is not 0.
- The value word holds a cell voltage in mV (cell monitor) or a current in 0.1 A (pack monitor).
- The demo PEC is a plain 16-bit checksum (polynomial 0x1021). A real chip has its own PEC algorithm, command codes and data layout; they are in its data sheet.
- The SPI stub accepts 4 bytes on a TX channel and 8 bytes on an RX channel and refuses other lengths.

---

## Part A: cell monitoring (`cdd/Cdd_CellMon.c`)

### Purpose
Read the voltage of every cell cyclically, check that the data can be trusted, and hand out values to the application.
The central rule: **a wrong voltage is worse than no voltage.** If the data cannot be trusted, the CDD gives no value.

### Public API
| Function | What it does |
| --- | --- |
| `Cdd_CellMon_Init` | Sets the module to RUNNING and clears all data. Calls before Init are reported to Det. |
| `Cdd_CellMon_MainFunction` | Cyclic function (10 ms in the demo). Reads one cell per call. |
| `Cdd_CellMon_GetCellVoltage(cell, &mv)` | Returns the last complete, valid voltage. `E_NOT_OK` before the first complete data set and in SAFE_STATE. |
| `Cdd_CellMon_GetCellStatus(cell, &flags)` | Returns `CDD_CELLMON_FLAG_UNDERVOLTAGE` and/or `CDD_CELLMON_FLAG_OVERVOLTAGE`. |
| `Cdd_CellMon_GetState` | UNINIT, RUNNING or SAFE_STATE. |
| `Cdd_CellMon_GetErrorCounter` | Number of failed transfers in a row (for tests and diagnosis). |

### States
```
UNINIT --Init--> RUNNING --3 failed transfers in a row--> SAFE_STATE
                                                          (only Cdd_CellMon_Init leaves it)
```

### What one MainFunction call does
```
call n:    1. a sequence is pending?   -> Cdd_CollectResult(): look at the result of the call before
           2. state RUNNING and no sequence pending?  -> Cdd_StartTransfer(next cell)
call n+1:  ... collect the result, start the next cell, and so on
```
- One cell is read per call. With 4 cells and a 10 ms cycle, a complete data set takes about 40 ms.
- The result is collected one call after the start, because the SPI transfer is asynchronous (see [the async SPI path](#the-asynchronous-spi-path)).
- The answer goes through four checks: transport OK, PEC OK, chip status OK, value plausible.

### Checks and reactions
| What happens | Detected by | Reaction |
| --- | --- | --- |
| SPI request cannot be started | `Spi_SetupEB` / `Spi_AsyncTransmit` return `E_NOT_OK` | counts as one error |
| Sequence failed or was canceled | `Spi_GetSequenceResult` | counts as one error |
| Sequence still PENDING after 4 calls | wait counter | `Spi_Cancel`, counts as one error |
| Wrong PEC or status word not 0 | `Cdd_Frame_CheckAnswer` | counts as one error |
| Value outside 2000..5000 mV | plausibility check | counts as one error |
| 3 errors in a row | debounce | Dem `0xA001` FAILED, SAFE_STATE |
| Complete good data set after 1 or 2 errors | commit | error counter back to 0, Dem `0xA001` PASSED |
| NULL pointer, cell number too large, call before Init | API checks | Det error, `E_NOT_OK` |

### Design points
- **Debouncing:** one bad transfer is ignored (`CDD_CELLMON_ERROR_DEBOUNCE` = 3). A new data set is started from cell 0 after every error, so no mixed old and new values are used.
- **Consistent data set:** values are collected in a private array and taken over together, only after **all 4 cells** were read successfully (`Cdd_CommitDataSet`). The application never sees half-updated data.
- **Safe state:** after a confirmed fault `GetCellVoltage` and `GetCellStatus` return `E_NOT_OK`. The old values are not handed out any more.
- **Limits:** under-voltage below 3000 mV and over-voltage above 4250 mV set a flag; they are warnings from the CDD, the reaction is up to the application.
- **Static buffers:** the TX and RX buffers are `static`, because the driver uses them after `Spi_AsyncTransmit` has returned.
- **Timeout of 4 calls:** the overcurrent sequence has bus priority. The cell monitor may wait behind it, so its timeout is longer than the worst wait (see [both together](#how-the-two-modules-work-together)).

### Configuration (`Cdd_CellMon.h`, generated on a real project)
| Constant | Value | Meaning |
| --- | --- | --- |
| `CDD_CELLMON_ERROR_DEBOUNCE` | 3 | failed transfers in a row until the fault is confirmed |
| `CDD_CELLMON_SPI_TIMEOUT_CYCLES` | 4 | calls a sequence may stay PENDING |
| `CDD_CELLMON_MIN_VALID_MV` / `MAX_VALID_MV` | 2000 / 5000 | plausible range |
| `CDD_CELLMON_UNDERVOLTAGE_MV` / `OVERVOLTAGE_MV` | 3000 / 4250 | warning flags |
| `CDD_CELLMON_DEM_E_COMM` | 0xA001 | Dem event for lost communication |
| `CELLMON_NUM_CELLS` | 4 | number of cells in the demo |

---

## Part B: Relay Box overcurrent monitor (`cdd/Cdd_OcStm.c`)

### Purpose
Check the pack current at the Relay Box when overcurrent is suspected, and **request the safe state** (open the relays)
if the overcurrent is confirmed or if the current can no longer be proven safe.
This is a functional safety feature, separate from reading cell voltages.

### Why a separate module and an event-based design
- **Different trigger:** the cell monitor reads on a fixed cycle. Overcurrent is suspected by an event (for example an alert pin or an ADC threshold interrupt).
- **Different safety goal and safe state:** opening the relays, not hiding cell values.
- **Freedom from interference:** it has its own SPI sequence and its own state machine, so a problem in the cell-voltage path cannot block or delay it. A test checks that the two chips fail independently.
- **Easy to review:** every state change goes through one function and one table.

### Public API
| Function | What it does |
| --- | --- |
| `Cdd_OcStm_Init` | Sets IDLE, clears queue and counters. |
| `Cdd_OcStm_StartStm` | **Event entry.** Call it when overcurrent is suspected. Accepted only in IDLE, otherwise `E_NOT_OK`. |
| `Cdd_OcStm_MainFunction` | Fast cyclic function. Looks at the answer, then handles all queued events. |
| `Cdd_OcStm_Reset` | Leaves OVERCURRENT or ERROR after diagnosis. Refused in other states. |
| `Cdd_OcStm_GetState` | Current state. |
| `Cdd_OcStm_IsSafeStateRequested` | 1 = the Relay Box shall open the relays. Latched. |
| `Cdd_OcStm_GetLastCurrent` | Last valid measurement in 0.1 A. `E_NOT_OK` if there is none. |

### States
| State | Meaning | Relay-open request |
| --- | --- | --- |
| `IDLE` | waiting for an event | no |
| `START` | a run has started, counters cleared | no |
| `WAIT_RX` | request sent, waiting for the answer | no |
| `OVERCURRENT` | overcurrent confirmed, **latched** | **yes** |
| `ERROR` | measurement not possible, **latched** | **yes** |

### Events
| Event | Raised by | Meaning |
| --- | --- | --- |
| `EV_START` | `StartStm` | trigger, for example the alert |
| `EV_TX_REQ` | `StartState`, `Remeasure` | send the measurement request |
| `EV_TX_FAIL` | `Tx_req` | the request could not be started |
| `EV_REMEASURE` | `Rx_Process` | first value over the limit: measure again |
| `EV_NO_LIMIT` | `Rx_Process` | value below the limit: false alarm |
| `EV_LIMIT_CONFIRMED` | `Rx_Process` | value over the limit in 2 measurements |
| `EV_RX_FAIL` | `Rx_Process` | SPI failed, PEC wrong, status not 0, or value not plausible |
| `EV_TIMEOUT` | `Rx_Process` | no answer in time |
| `EV_RESET` | `Reset` | leave a latched state |

### Transition table (this is the table in the code)
| From | Event | To | Action |
| --- | --- | --- | --- |
| IDLE | `EV_START` | START | `StartState`: clear counters, post `EV_TX_REQ` |
| START | `EV_TX_REQ` | WAIT_RX | `Tx_req`: `Spi_SetupEB` x2, `Spi_AsyncTransmit` |
| WAIT_RX | `EV_NO_LIMIT` | IDLE | `FinishStm`: Dem `0xA101` PASSED |
| WAIT_RX | `EV_REMEASURE` | START | `Remeasure`: post `EV_TX_REQ` |
| WAIT_RX | `EV_LIMIT_CONFIRMED` | OVERCURRENT | set relay-open request, Dem `0xA101` FAILED |
| WAIT_RX | `EV_RX_FAIL` | ERROR | set relay-open request, Dem `0xA102` FAILED |
| WAIT_RX | `EV_TIMEOUT` | ERROR | set relay-open request, Dem `0xA102` FAILED |
| WAIT_RX | `EV_TX_FAIL` | ERROR | set relay-open request, Dem `0xA102` FAILED |
| OVERCURRENT | `EV_RESET` | IDLE | clear the latch |
| ERROR | `EV_RESET` | IDLE | clear the latch |

Any other combination is **rejected**: the state stays unchanged and Det reports `DET_E_INVALID_TRANSITION`.

```
IDLE --EV_START--> START --EV_TX_REQ--> WAIT_RX --EV_NO_LIMIT----------------> IDLE   (false alarm)
                     ^                     |--EV_REMEASURE (1st sample over)--> START  (measure again)
                     |_____________________|
                                           |--EV_LIMIT_CONFIRMED (2nd sample)-> OVERCURRENT (relay OPEN requested)
                                           |--EV_RX_FAIL / EV_TIMEOUT / EV_TX_FAIL -> ERROR (relay OPEN requested)
OVERCURRENT or ERROR --EV_RESET--> IDLE   (only after diagnosis)
```

### The functions of one run
`StartStm -> StartState -> Tx_req -> Rx_Process -> FinishStm`

| Function | Role |
| --- | --- |
| `Cdd_OcStm_StartStm` | event entry, puts `EV_START` into the queue (only in IDLE) |
| `StartState` (static) | entry action of START: clears the counters, asks for the first measurement |
| `Tx_req` (static) | builds the 4-byte request and starts the SPI sequence (`Spi_SetupEB`, `Spi_AsyncTransmit`) |
| `Rx_Process` (static) | reads `Spi_GetSequenceResult`, checks PEC, status and range, turns the result into an event |
| `SetState` (static) | the **only** function that changes the state: finds (state, event) in the table, changes state, runs the action |
| `FinishStm` (static) | end of a run without a fault: reports PASSED to Dem |

### Example: confirmed overcurrent (alert with 350 A, limit 300 A)
```
call 0   StartStm()          queue: EV_START
         MainFunction        IDLE -> START (StartState) -> WAIT_RX (Tx_req, request 1 sent)
call 1   MainFunction        Rx_Process: 350 A > limit, first sample  -> EV_REMEASURE
                             WAIT_RX -> START -> WAIT_RX (request 2 sent)
call 2   MainFunction        Rx_Process: 350 A > limit, second sample -> EV_LIMIT_CONFIRMED
                             WAIT_RX -> OVERCURRENT: relay OPEN requested, Dem 0xA101 FAILED
later    Reset()             OVERCURRENT -> IDLE after diagnosis, request cleared
```
On a real ECU this `MainFunction` would run in a fast task (for example 1 ms), so the decision is made after about 2 ms plus the SPI time.

### Design points
- **Two samples over the limit** (`CDD_OCSTM_CONFIRM_COUNT` = 2) are needed, so a single noisy value does not open the relays. A single spike followed by a normal value ends in IDLE (test `Test_TransientPeak`).
- **No silent "all fine":** a wrong PEC, a status error, an implausible value (above 600.0 A), a failed SPI transfer or no answer leads to ERROR. The current can no longer be proven safe, so the relay-open request is set there too.
- **Latched states:** OVERCURRENT and ERROR stay until `Cdd_OcStm_Reset`. Opening a relay under load is a real safety decision, so the flag is not cleared by a good measurement.
- **Event queue:** size 4. Events are handled in order. On a real ECU the queue must be protected against the interrupt that posts events.
- **Bounded run time:** one `MainFunction` call handles at most 8 events, so it cannot run for too long.
- **Static buffers** for SPI, like in the cell monitor.
- The module only sets a **flag**. The Relay Box driver or the application reads `Cdd_OcStm_IsSafeStateRequested()` and opens the relays.

### Configuration (`Cdd_OcStm.h`)
| Constant | Value | Meaning |
| --- | --- | --- |
| `CDD_OCSTM_LIMIT_01A` | 3000 | overcurrent limit: 300.0 A (unit 0.1 A) |
| `CDD_OCSTM_MAX_VALID_01A` | 6000 | above this the reading is implausible (600.0 A) |
| `CDD_OCSTM_CONFIRM_COUNT` | 2 | measurements over the limit until the fault is confirmed |
| `CDD_OCSTM_SPI_TIMEOUT_CYCLES` | 2 | calls the sequence may stay PENDING |
| `CDD_OCSTM_DEM_E_OVERCURRENT` | 0xA101 | Dem event: overcurrent |
| `CDD_OCSTM_DEM_E_MEASUREMENT` | 0xA102 | Dem event: measurement not possible |

---

## How the two modules work together
- **Independent:** each module has its own chip, SPI sequence, buffers, state and Dem events. A failing chip affects only its own module (test `Test_ChipsAreIndependent`).
- **One SPI bus:** both sequences use the same bus. The stub serves the **higher-numbered sequence first**, that is the overcurrent sequence. Safety reactions have priority over monitoring.
- **Waiting is not an error:** an overcurrent run needs two transfers, so the cell monitor may wait behind them. Its timeout (4 calls) is longer than that wait. The test `Test_CellMonitorNotStarved` checks that the cell monitor never counts an error while it waits for the bus.
- **Open point:** in this demo a cell-monitor SAFE_STATE does **not** request the relays to open. On a real project the safety concept decides which fault leads to which reaction (for example, over-voltage of a cell may also have to open the relays). This would be a second request source next to `Cdd_OcStm_IsSafeStateRequested()`.

## The asynchronous SPI path
Both CDDs use external-buffer (EB) channels and an asynchronous sequence, as many real projects do:
```
Start of a transfer:   Spi_SetupEB(TX channel, txBuf, NULL, 4)    where the data to send is
                       Spi_SetupEB(RX channel, NULL, rxBuf, 8)    where the answer will be stored
                       Spi_AsyncTransmit(sequence)                returns at once, the transfer runs
next MainFunction:     Spi_GetSequenceResult(sequence)
                         SPI_SEQ_PENDING   -> wait; after the timeout: Spi_Cancel() and count an error
                         SPI_SEQ_OK        -> check PEC, status, plausibility, use the value
                         SPI_SEQ_FAILED / SPI_SEQ_CANCELED -> count an error
```
Points worth explaining in an interview:
- The buffers are `static` because the driver uses them after `Spi_AsyncTransmit` has returned.
- `Spi_SetupEB` and `Spi_AsyncTransmit` are refused while the same sequence is PENDING. The stub models this.
- `Spi_MainFunction_Handling` plays the hardware (interrupt or DMA on a real ECU) and completes **one** pending sequence per call, the highest-numbered first.
- `Spi_Stub_SetBusyCycles(sequence, cycles)` lets a test make a transfer slow, to trigger the timeout path.
- `Spi_Stub_Reset()` resets the stub between tests.
The stub follows the AUTOSAR function names and result values, but it is simplified (2 sequences, 4 channels, fixed frame lengths).

## The demo run
`make run` starts the demo. It plays the OS with a 10 ms tick and injects events:

| Time | Event | What you should see |
| --- | --- | --- |
| 0 to 40 ms | start | cells show `n/a`: no complete data set yet |
| 30 ms | alert, current 10.0 A (false alarm) | STM goes to WAIT_RX, then back to IDLE; Dem `0xA101 PASSED` |
| 50 ms | first complete data set | all four cells show a voltage |
| 60 ms | alert, current 350.0 A | WAIT_RX twice (two samples) |
| 80 ms | | `OVERCURRENT`, `relay OPEN requested`, Dem `0xA101 FAILED` |
| 80 ms | cell 2 set to 4300 mV | shown from 110 ms as `(OV)`, a full data set later |
| 110 ms | diagnosis done, current back to 10.0 A, `Reset` | STM back to IDLE, relay request cleared |
| 140 ms | PEC errors on the cell chip | after 3 errors in a row: Dem `0xA001 FAILED` |
| 160 ms | | cell monitor in `SAFE_STATE`, all cells `n/a`; the overcurrent STM keeps working |

How to read the output: `n/a` means the getter returned `E_NOT_OK` (no trusted value); `RUNNING` and `SAFE_STATE` are the cell monitor states; the second line of each tick is the overcurrent STM and its relay request.

## Tests
`make test` runs three test programs. Each prints `PASS` per check and `ALL TESTS PASSED` at the end. A failing check prints `FAIL`.

**`tests/test_cdd.c`: cell monitor and frames**
- no value before the first complete data set; normal read of all cells
- `Spi_SetupEB` rules and `Spi_GetSequenceResult` results
- over-voltage flag
- debounce: errors below the limit do not cause SAFE_STATE; recovery before the limit resets the counter; 3 in a row go to SAFE_STATE
- no values are handed out in SAFE_STATE
- implausible value; SPI timeout and cancel
- Det checks (NULL pointer, bad cell number, call before Init)
- frame format (4 and 8 bytes), PEC detects a changed byte, SPI rejects the wrong length, the chip ignores a request with a wrong PEC

**`tests/test_ocstm.c`: overcurrent STM**
- no trigger means no action; false alarm returns to IDLE
- confirmed overcurrent gives OVERCURRENT with a relay-open request; a transient peak does not
- SPI failure, wrong PEC, implausible value and timeout all give ERROR with a relay-open request
- `StartStm` and `Reset` are accepted only in the right states
- event queue and transition table: no Det error without events (an invalid transition would be reported to Det)
- bus priority; cell monitor is not starved; the two chips fail independently

**`tests/test_stm.c`**: the separate generic state machine.

## Build and run
Mac: install the compiler once with `xcode-select --install`, then in this folder:
```
make          # build
make test     # run the unit tests
make run      # run the demos with fault injection
```
Linux works the same way (gcc). The build uses strict warnings (`-Wall -Wextra -Wpedantic -Werror`) with `-std=c99`.

## GitHub
1. Create a new repository and push this folder (`git add -A`, `git commit`, `git push`).
2. `.github/workflows/ci.yml` builds and tests on Ubuntu and macOS on every push. Check the Actions tab; a green tick means the build and all tests pass.

## What this demo is not
- The frames, command codes, PEC and data layout are **invented**. They are not taken from any data sheet. To use a real chip, replace `Cdd_Frame.c` and the command codes with the real format from its documentation.
- The CDD is configured and integrated through ARXML on a real project, and the generator creates the RTE and the configuration.
- The Spi calls go to the MCAL of your microcontroller (for example on Aurix), built with the target toolchain.
- Functional safety measures (for example ISO 26262 safety mechanisms, E2E protection, timing checks, a reviewed safety concept) are specified and verified. The demo shows the structure and the thinking, not a production implementation.

## Generic state machine example (stm/)
`stm/Stm.c` is a small table-driven state machine for a generic request/response exchange. It is independent of the SPI stubs.
Every public function raises an **event**; only `Stm_SetState()` assigns the state variable, using the transition table.
Events that are not allowed in the current state are rejected and the state stays unchanged.

| Function | Event raised | Effect |
| --- | --- | --- |
| `Stm_Start` | START | IDLE to READY |
| `Stm_TxReq` | TX_REQ | READY or RX_DONE to TX_PENDING (request stored, ready to send) |
| `Stm_RxProcess` | RX_OK, RX_BAD or TIMEOUT | with data: checksum ok gives RX_DONE, else ERROR; without data: counts ticks, timeout gives ERROR |
| `Stm_Finish` | FINISH | READY, RX_DONE or ERROR to IDLE |
| `Stm_SetState` | any event | the only place that changes the state |
| `Stm_GetState` | none | returns the current state |
