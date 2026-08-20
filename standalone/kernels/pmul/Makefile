SYSROOT := /usr/riscv64-linux-gnu
CC      := clang
MAKEFILE_DIR := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
PROJECT_ROOT := $(abspath $(MAKEFILE_DIR)/../../..)
STANDALONE_ROOT := $(PROJECT_ROOT)/standalone
KERNEL_ROOT := $(STANDALONE_ROOT)/kernels
CFLAGS  := -O2 \
            --target=riscv64-linux-gnu \
            -march=rv64gcv \
            -mabi=lp64d \
            -fuse-ld=lld \
            --sysroot=$(SYSROOT) \
            -std=c11

# Scalar build: same flags but no vector extension
CFLAGS_SCALAR := -O2 \
                  --target=riscv64-linux-gnu \
                  -march=rv64gc \
                  -mabi=lp64d \
                  --sysroot=$(SYSROOT) \
                  -std=c11

# All new gem5 output is owned by the canonical development runner.  The
# legacy target names remain for reproducibility, but no target writes the local m5out tree.
GEM5    = $(PROJECT_ROOT)/tools/gem5/run_gem5.sh --run --run-id legacy-$@ --workload
GEM5CFG :=

BIN_BENCH     := bin/bench_barrett
BIN_BENCH_FUSED := bin/bench_barrett_fused
BIN_BENCH_MAC := bin/bench_poly_mac
BIN_BENCH_ARA := bin/bench_barrett_ara_compat

# Linkable object files for OpenFHE injection
OBJ_RVV              := bin/barrett-rvv.o
OBJ_BARRETT_SCALAR   := bin/barrett_scalar_rvv.o
OBJ_MAC_RVV          := bin/poly_mac_rvv.o
OBJ_MODADD_RVV       := bin/modadd_rvv.o

.PHONY: all run_bench run_bench_fused run_bench_mac run_bench_ara_compat clean

all: $(BIN_BENCH) $(BIN_BENCH_FUSED) $(BIN_BENCH_ARA) $(BIN_BENCH_MAC) $(OBJ_RVV) $(OBJ_BARRETT_SCALAR) $(OBJ_MAC_RVV) $(OBJ_MODADD_RVV)

$(OBJ_MODADD_RVV): modadd_rvv.c modadd_rvv.h
	mkdir -p bin
	$(CC) $(CFLAGS) -c modadd_rvv.c -o $(OBJ_MODADD_RVV)

$(OBJ_RVV): barrett_rvv.c barrett_rvv.h
	mkdir -p bin
	$(CC) $(CFLAGS) -c barrett_rvv.c -o $(OBJ_RVV)

$(OBJ_BARRETT_SCALAR): barrett_scalar_rvv.c barrett_rvv.h
	mkdir -p bin
	$(CC) $(CFLAGS) -c barrett_scalar_rvv.c -o $(OBJ_BARRETT_SCALAR)

$(BIN_BENCH): bench_barrett.c barrett_rvv.h $(OBJ_RVV)
	mkdir -p bin
	$(CC) $(CFLAGS) -static bench_barrett.c $(OBJ_RVV) -o $(BIN_BENCH)

$(BIN_BENCH_FUSED): bench_barrett_fused.c barrett_rvv.h $(OBJ_RVV)
	mkdir -p bin
	$(CC) $(CFLAGS) -static bench_barrett_fused.c $(OBJ_RVV) -o $(BIN_BENCH_FUSED)

$(BIN_BENCH_ARA): bench_barrett_ara_compat.c barrett_rvv.h $(OBJ_RVV)
	mkdir -p bin
	$(CC) $(CFLAGS) -static bench_barrett_ara_compat.c $(OBJ_RVV) -o $(BIN_BENCH_ARA)

$(OBJ_MAC_RVV): poly_mac_rvv.c poly_mac_rvv.h
	mkdir -p bin
	$(CC) $(CFLAGS) -c poly_mac_rvv.c -o $(OBJ_MAC_RVV)

$(BIN_BENCH_MAC): bench_poly_mac.c poly_mac_rvv.h $(OBJ_MAC_RVV)
	mkdir -p bin
	$(CC) $(CFLAGS) -static bench_poly_mac.c $(OBJ_MAC_RVV) -o $(BIN_BENCH_MAC)

run_bench: $(BIN_BENCH)
	$(GEM5) $(GEM5CFG) $(BIN_BENCH)

run_bench_fused: $(BIN_BENCH_FUSED)
	$(GEM5) $(GEM5CFG) $(BIN_BENCH_FUSED)

run_bench_ara_compat: $(BIN_BENCH_ARA)
	$(GEM5) $(GEM5CFG) --mem-size 2GiB $(BIN_BENCH_ARA)

run_bench_mac: $(BIN_BENCH_MAC)
	$(GEM5) $(GEM5CFG) $(BIN_BENCH_MAC)

clean:
	rm -rf bin
