# AUTOSAR CDD demo: cell monitor over SPI

A small, runnable example that shows what a Complex Device Driver (CDD) is and how it behaves.
It compiles on a Mac or on GitHub with a normal C compiler. It is **not** a real AUTOSAR stack:
the BSW modules (Spi, Det, Dem) are simple stubs, and the "chip" is a simulation.

## What a CDD is
AUTOSAR defines standard drivers for common hardware. For anything without a standard
(a special cell-monitor chip, a pyro driver, a custom protocol) you write a **Complex Device Driver**.
It is a BSW module that:
- may access hardware, or use other BSW modules such as the SPI driver;
- offers its own API to the application layer (through the RTE on a real ECU);
- is called cyclically by the OS through a `MainFunction`.

## Layers in this demo
```
  app/main.c           "Application SWC" + "OS": calls the MainFunction every 10 ms, reads values
        |
  cdd/Cdd_CellMon.c    THE CDD: reads cells, checks the answer, debounces errors, goes to safe state
        |
  bsw_stubs/Spi.c      stub of the SPI driver (MCAL on a real ECU): Spi_SetupEB, Spi_AsyncTransmit,
                       Spi_GetSequenceResult, Spi_Cancel, Spi_MainFunction_Handling
        |
  sim/CellMonitorChip  simulated chip with fault injection (bad CRC, no response, wrong values)
```
Also stubbed: `Det` (development errors, e.g. NULL pointer) and `Dem` (production errors, e.g. communication lost).

## What the CDD does (read `cdd/Cdd_CellMon.c`)
1. **Init** sets the module to RUNNING. Calls before Init are reported to Det.
2. **MainFunction** works as a small state machine, one cell per call: first it collects the result of the sequence started in the previous call, then it starts the next one (see the SPI section below). It runs four checks: transport OK, CRC OK, chip status OK, value plausible.
3. **Debouncing:** one bad transfer is ignored. After 3 bad transfers in a row (CRC error, chip not answering, implausible value, or timeout) the fault is confirmed and reported to Dem.
4. **Safe state:** after a confirmed fault the CDD stops handing out values. A wrong voltage is worse than no voltage.
5. **Consistent data:** new values are taken over only after all 4 cells of one data set were read successfully. Until the first complete data set exists, the getter returns E_NOT_OK.
6. **API checks:** NULL pointers and invalid cell numbers are rejected and reported to Det.

## The asynchronous SPI path (Spi_SetupEB and Spi_GetSequenceResult)
The CDD uses external-buffer (EB) channels and an asynchronous sequence, as many real projects do:
```
Cdd_StartTransfer():   Spi_SetupEB(TX channel, txBuf, NULL, len)    where the data to send is
                       Spi_SetupEB(RX channel, NULL, rxBuf, len)    where the answer will be stored
                       Spi_AsyncTransmit(sequence)                  returns at once, transfer runs
next MainFunction:     Spi_GetSequenceResult(sequence)
                         SPI_SEQ_PENDING   -> wait; after 2 cycles: Spi_Cancel() and count an error
                         SPI_SEQ_OK        -> check CRC, status, plausibility, store the value
                         SPI_SEQ_FAILED / SPI_SEQ_CANCELED -> count an error
```
Points worth explaining in an interview:
- The buffers are `static` in the CDD because the driver uses them after `Spi_AsyncTransmit` has returned.
- `Spi_SetupEB` and `Spi_AsyncTransmit` are refused while the sequence is PENDING. The stub models this.
- The stub's `Spi_MainFunction_Handling` plays the hardware (interrupt/DMA on a real ECU) and completes the transfer.
- `Spi_Stub_SetBusyCycles()` lets a test make the transfer slow to trigger the timeout path.
The stub follows the AUTOSAR function names and result values, but it is simplified (one sequence, two channels, fixed length).

## Build and run
Mac: install the compiler once with `xcode-select --install`, then in this folder:
```
make          # build
make test     # run the unit tests
make run      # run the demo with fault injection
```
Linux works the same way (gcc). The build uses strict warnings (`-Wall -Wextra -Wpedantic -Werror`).

## GitHub
1. Create a new repository and push this folder.
2. `.github/workflows/ci.yml` builds and tests on Ubuntu and macOS on every push. Check the Actions tab.

## What a real project adds
- The CDD is configured and integrated through ARXML, and the generator creates the RTE and the configuration.
- The Spi calls go to the MCAL of your microcontroller (for example on Aurix), built with the target toolchain.
- Functional safety measures (for example ISO 26262 safety mechanisms, E2E protection, timing checks) are specified and reviewed.
This demo shows the structure and the thinking, not a production implementation.

## State machine example (stm/)
`stm/Stm.c` is a small table-driven state machine for a request/response exchange.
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

Run it with `make run` (demo) and `make test` (tests).

## Relay Box overcurrent monitor (cdd/Cdd_OcStm.c)
A second, separate CDD module. The cell monitor reads on a fixed cycle. This module is **event-based**: it starts
when overcurrent is suspected at the Relay Box (for example an alert from the current sensor) and it has its own
safety reaction, so it is kept apart from the cell-voltage path.

```
IDLE --EV_START--> START --EV_TX_REQ--> WAIT_RX --EV_NO_LIMIT----------> IDLE        (false alarm)
                                           |--EV_REMEASURE (1st sample over limit)--> START (measure again)
                                           |--EV_LIMIT_CONFIRMED (2nd sample)------> OVERCURRENT  (relay OPEN requested)
                                           |--EV_RX_FAIL / EV_TIMEOUT / EV_TX_FAIL--> ERROR       (relay OPEN requested)
OVERCURRENT or ERROR --EV_RESET--> IDLE   (only after diagnosis)
```
| Function | Role |
|---|---|
| `Cdd_OcStm_StartStm` | event entry, accepted only in IDLE |
| `Cdd_OcStm_StartState` (static) | entry action of START: clears the counters, asks for the first measurement |
| `Tx_req` (static) | starts the SPI sequence (`Spi_SetupEB`, `Spi_AsyncTransmit`) on the overcurrent sequence |
| `Rx_Process` (static) | reads `Spi_GetSequenceResult`, checks CRC and range, raises the next event |
| `SetState` (static) | the only function that changes the state, using the transition table |
| `FinishStm` (static) | end of a run without fault: reports PASSED to Dem |

Design points:
- Two samples over the limit are needed, so a single noisy value does not open the relays.
- A value that is not plausible, a wrong CRC or no answer leads to ERROR, not to a silent "all fine". Because the current can no longer be proven safe, the relay-open request is set there too.
- Both modules share one SPI bus, but each has its own sequence. The stub serves the overcurrent sequence first. The cell monitor's SPI timeout (4 cycles) is longer than the worst wait behind an overcurrent run, so waiting is not counted as an error. A test checks this.
- The state OVERCURRENT is latched and is left only by `Cdd_OcStm_Reset`.
- The current value comes from the same simulated chip here. For the real Relay Box, replace the frame handling in `Tx_req` and `Rx_Process`.

## Generic state machine example (stm/)
The `stm/` folder holds a small generic request/response state machine with the same function names (`Stm_Start`, `Stm_TxReq`, `Stm_RxProcess`, `Stm_SetState`, `Stm_Finish`). It is independent of the SPI stubs.
