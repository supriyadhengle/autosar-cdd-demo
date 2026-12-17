# Builds with any C compiler (clang on macOS, gcc on Linux). No other tools needed.
CC      ?= cc
CFLAGS  ?= -std=c99 -Wall -Wextra -Wpedantic -Werror -O1
INCS    = -Iinclude -Ibsw_stubs -Isim -Icdd -Istm
LIB_SRC = cdd/Cdd_CellMon.c cdd/Cdd_OcStm.c bsw_stubs/Spi.c bsw_stubs/Det.c bsw_stubs/Dem.c cdd/Cdd_Frame.c sim/Sim_CellMonitor.c sim/Sim_PackMonitor.c

all: build/demo build/test_cdd build/test_ocstm build/stm_demo build/test_stm

build:
	mkdir -p build

build/demo: build app/main.c $(LIB_SRC)
	$(CC) $(CFLAGS) $(INCS) app/main.c $(LIB_SRC) -o $@

build/test_cdd: build tests/test_cdd.c $(LIB_SRC)
	$(CC) $(CFLAGS) $(INCS) tests/test_cdd.c $(LIB_SRC) -o $@

build/stm_demo: build app/stm_demo.c stm/Stm.c
	$(CC) $(CFLAGS) $(INCS) app/stm_demo.c stm/Stm.c -o $@

build/test_stm: build tests/test_stm.c stm/Stm.c
	$(CC) $(CFLAGS) $(INCS) tests/test_stm.c stm/Stm.c -o $@

build/test_ocstm: build tests/test_ocstm.c $(LIB_SRC)
	$(CC) $(CFLAGS) $(INCS) tests/test_ocstm.c $(LIB_SRC) -o $@

run: build/demo build/stm_demo
	./build/demo
	./build/stm_demo

test: build/test_cdd build/test_ocstm build/test_stm
	./build/test_cdd
	./build/test_ocstm
	./build/test_stm

clean:
	rm -rf build

.PHONY: all run test clean
