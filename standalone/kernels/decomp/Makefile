MAKEFILE_DIR := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
PROJECT_ROOT := $(abspath $(MAKEFILE_DIR)/../../..)
STANDALONE_ROOT := $(PROJECT_ROOT)/standalone
KERNEL_ROOT := $(STANDALONE_ROOT)/kernels

OPENFHE_RVV ?= $(PROJECT_ROOT)/openfhe-install

CC  := clang
CXX := clang++

CFLAGS := \
    --target=riscv64-linux-gnu \
    -march=rv64gcv -mabi=lp64d \
    --sysroot=/usr/riscv64-linux-gnu \
    -O3 -std=c11

CXXFLAGS := \
    --target=riscv64-linux-gnu \
    -march=rv64gcv -mabi=lp64d \
    --sysroot=/usr/riscv64-linux-gnu \
    -std=c++17 -O3 \
    -DMATHBACKEND=4 -DOPENFHE_VERSION=1.3.1 \
    -I$(OPENFHE_RVV)/include/openfhe \
    -I$(OPENFHE_RVV)/include/openfhe/core \
    -I$(OPENFHE_RVV)/include/openfhe/pke \
    -I$(OPENFHE_RVV)/include/openfhe/binfhe \
    -I$(OPENFHE_RVV)/include/openfhe/cereal \
    -I$(KERNEL_ROOT)/decomp

bin/switch_crt_basis_rvv.o: switch_crt_basis_rvv.c switch_crt_basis_rvv.h
	mkdir -p bin
	$(CC) $(CFLAGS) -c $< -o $@

bin/dcrtpoly_approx_switch_rvv_override.o: dcrtpoly_approx_switch_rvv_override.cpp \
        switch_crt_basis_rvv.h
	mkdir -p bin
	$(CXX) $(CXXFLAGS) -c $< -o $@

bin/signed_decomp_rvv.o: signed_decomp_rvv.c signed_decomp_rvv.h
	mkdir -p bin
	$(CC) $(CFLAGS) -c $< -o $@

bin/signed_decomp_rvv_override.o: signed_decomp_rvv_override.cpp \
        signed_decomp_rvv.h
	mkdir -p bin
	$(CXX) $(CXXFLAGS) -c $< -o $@

all: bin/switch_crt_basis_rvv.o bin/dcrtpoly_approx_switch_rvv_override.o \
     bin/signed_decomp_rvv.o bin/signed_decomp_rvv_override.o

.PHONY: all clean
clean:
	rm -rf bin
