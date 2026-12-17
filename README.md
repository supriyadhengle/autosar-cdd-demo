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
  bsw_stubs/Spi.c      stub of the SPI driver (MCAL on a real ECU)
        |
  sim/CellMonitorChip  simulated chip with fault injection (bad CRC, no response, wrong values)
```
Also stubbed: `Det` (development errors, e.g. NULL pointer) and `Dem` (production errors, e.g. communication lost).

## What the CDD does (read `cdd/Cdd_CellMon.c`)
1. **Init** sets the module to RUNNING. Calls before Init are reported to Det.
2. **MainFunction** reads every cell over SPI and runs four checks: transport OK, CRC OK, chip status OK, value plausible.
3. **Debouncing:** one bad cycle is ignored. After 3 bad cycles in a row the fault is confirmed and reported to Dem.
4. **Safe state:** after a confirmed fault the CDD stops handing out values. A wrong voltage is worse than no voltage.
5. **Consistent data:** new values are taken over only if all cells were read successfully in the same cycle.
6. **API checks:** NULL pointers and invalid cell numbers are rejected and reported to Det.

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
