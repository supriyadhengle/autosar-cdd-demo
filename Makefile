# Builds with any C compiler (clang on macOS, gcc on Linux). No other tools needed.
CC      ?= cc
CFLAGS  ?= -std=c99 -Wall -Wextra -Wpedantic -Werror -O1
INCS    = -Iinclude -Ibsw_stubs -Isim -Icdd
LIB_SRC = cdd/Cdd_CellMon.c bsw_stubs/Spi.c bsw_stubs/Det.c bsw_stubs/Dem.c sim/CellMonitorChip.c

all: build/demo build/test_cdd

build:
	mkdir -p build

build/demo: build app/main.c $(LIB_SRC)
	$(CC) $(CFLAGS) $(INCS) app/main.c $(LIB_SRC) -o $@

build/test_cdd: build tests/test_cdd.c $(LIB_SRC)
	$(CC) $(CFLAGS) $(INCS) tests/test_cdd.c $(LIB_SRC) -o $@

run: build/demo
	./build/demo

test: build/test_cdd
	./build/test_cdd

clean:
	rm -rf build

.PHONY: all run test clean
