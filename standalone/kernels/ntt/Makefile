CC = clang

MAKEFILE_DIR := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
PROJECT_ROOT := $(abspath $(MAKEFILE_DIR)/../../..)
STANDALONE_ROOT := $(PROJECT_ROOT)/standalone
KERNEL_ROOT := $(STANDALONE_ROOT)/kernels

SYSROOT = /usr/riscv64-linux-gnu
C_FLAGS = -O2 \
          --target=riscv64-linux-gnu \
          -march=rv64gcv \
          -mabi=lp64d \
          -fuse-ld=lld \
          --sysroot=$(SYSROOT)

SRC = ntt-rvv.cpp

.PHONY: all
all: bin/ntt-rvv.o bin/batch_ntt_rvv.o bin/ntt_j_vec_rvv.o bin/test

bin/ntt-rvv.o: $(SRC)
	mkdir -p bin
	$(CC) $(C_FLAGS) $^ -o $@ -c

bin/batch_ntt_rvv.o: batch_ntt_rvv.c
	mkdir -p bin
	$(CC) $(C_FLAGS) $^ -o $@ -c

bin/ntt_j_vec_rvv.o: ntt_j_vec_rvv.c
	mkdir -p bin
	$(CC) $(C_FLAGS) $^ -o $@ -c

bin/test: test.cpp bin/ntt-rvv.o
	mkdir -p bin
	$(CC) $(C_FLAGS) -static $^ -o $@ -lm

# Standalone NTT speedup control benchmark (handwritten scalar vs vector).
# The scalar control group MUST NOT be auto-vectorized: compile this TU with
# -O3 (fair, strong scalar opt) but -fno-vectorize -fno-slp-vectorize.
bin/bench_ntt_ref: bench_ntt_ref.cpp bin/ntt-rvv.o ntt-rvv.h
	mkdir -p bin
	$(CC) --target=riscv64-linux-gnu -march=rv64gcv -mabi=lp64d -fuse-ld=lld \
	      --sysroot=$(SYSROOT) -O3 -fno-vectorize -fno-slp-vectorize \
	      -static bench_ntt_ref.cpp bin/ntt-rvv.o -o $@ -lm

.PHONY: clean
clean:
	rm -rf bin
