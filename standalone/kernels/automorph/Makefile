SYSROOT  := /usr/riscv64-linux-gnu
LIBSTDCXX :=  # not needed: pure C
MAKEFILE_DIR := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
PROJECT_ROOT := $(abspath $(MAKEFILE_DIR)/../../..)
STANDALONE_ROOT := $(PROJECT_ROOT)/standalone
KERNEL_ROOT := $(STANDALONE_ROOT)/kernels

CC      := clang
CFLAGS  := -O2 \
            --target=riscv64-linux-gnu \
            -march=rv64gcv \
            -mabi=lp64d \
            -fuse-ld=lld \
            --sysroot=$(SYSROOT) \
            -std=c11

# Route historical target names through the canonical development runner.
GEM5    = $(PROJECT_ROOT)/tools/gem5/run_gem5.sh --run --run-id legacy-$@ --workload
GEM5CFG :=

SRCS_LIB := automorph_scalar.c automorph_rvv.c automorph_precomp_rvv.c
OBJS_LIB := $(SRCS_LIB:%.c=bin/%.o)
BIN      := bin/bench_automorph
BIN_PRECOMP := bin/bench_precomp_ara_compat

.PHONY: all benchmark run run_precomp_ara_compat clean

all: benchmark

benchmark: $(BIN)

$(BIN_PRECOMP): $(OBJS_LIB) bench_precomp_ara_compat.c automorph.h
	mkdir -p bin
	$(CC) $(CFLAGS) -static \
	    $(OBJS_LIB) bench_precomp_ara_compat.c \
	    -o $(BIN_PRECOMP) -lm

bin/%.o: %.c automorph.h
	mkdir -p bin
	$(CC) $(CFLAGS) -c $< -o $@

bin/automorph_precomp_rvv_prof.o: automorph_precomp_rvv.c automorph.h
	mkdir -p bin
	$(CC) $(CFLAGS) -DPROFILE_CYCLES -c $< -o $@

$(BIN): $(OBJS_LIB) bench_automorph.c automorph.h
	mkdir -p bin
	$(CC) $(CFLAGS) -static \
	    $(OBJS_LIB) bench_automorph.c \
	    -o $(BIN) -lm

run: $(BIN)
	$(GEM5) $(GEM5CFG) $(BIN)

run_precomp_ara_compat: $(BIN_PRECOMP)
	$(GEM5) $(GEM5CFG) --mem-size 2GiB $(BIN_PRECOMP)

clean:
	rm -rf bin
