MAKEFILE_DIR := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
PROJECT_ROOT := $(abspath $(MAKEFILE_DIR)/../..)
STANDALONE_ROOT := $(PROJECT_ROOT)/standalone
KERNEL_ROOT := $(STANDALONE_ROOT)/kernels

OPENFHE_SCALAR ?= $(PROJECT_ROOT)/openfhe-install-clang18
OPENFHE_RVV    ?= $(PROJECT_ROOT)/openfhe-install
OPENFHE_BASELINE ?= $(PROJECT_ROOT)/openfhe-install-baseline

NTT_OBJ             := $(KERNEL_ROOT)/ntt/bin/ntt-rvv.o
BARRETT_RVV         := $(KERNEL_ROOT)/pmul/bin/barrett-rvv.o
BARRETT_SCALAR_RVV  := $(KERNEL_ROOT)/pmul/bin/barrett_scalar_rvv.o
MODADD_RVV          := $(KERNEL_ROOT)/pmul/bin/modadd_rvv.o
AUTOMORPH_RVV       := $(KERNEL_ROOT)/automorph/bin/automorph_precomp_rvv.o
DECOMP_RVV          := $(KERNEL_ROOT)/decomp/bin/switch_crt_basis_rvv.o
DECOMP_OVERRIDE     := $(KERNEL_ROOT)/decomp/bin/dcrtpoly_approx_switch_rvv_override.o
LIBSTDCXX      := /usr/lib/gcc-cross/riscv64-linux-gnu/13

CXX := clang++
CXXFLAGS_COMMON := \
    --target=riscv64-linux-gnu \
    -march=rv64gcv -mabi=lp64d \
    -fuse-ld=lld \
    --sysroot=/usr/riscv64-linux-gnu \
    -std=c++17 -O3 \
    -DMATHBACKEND=4 -DOPENFHE_VERSION=1.3.1

SMALL_FLAGS := -DRING_DIM=4096 -DBATCH_SIZE=64

# ── scalar: openfhe-install-clang18, no RVV patches ──────────────────────────
CXXFLAGS_SCALAR := $(CXXFLAGS_COMMON) \
    -I$(OPENFHE_SCALAR)/include/openfhe \
    -I$(OPENFHE_SCALAR)/include/openfhe/core \
    -I$(OPENFHE_SCALAR)/include/openfhe/pke \
    -I$(OPENFHE_SCALAR)/include/openfhe/binfhe \
    -I$(OPENFHE_SCALAR)/include/openfhe/cereal

LDFLAGS_SCALAR := \
    -L$(OPENFHE_SCALAR)/lib \
    -L$(LIBSTDCXX) \
    -Wl,--start-group \
      -lOPENFHEpke_static -lOPENFHEbinfhe_static -lOPENFHEcore_static \
    -Wl,--end-group \
    -static -lstdc++ -lm

# ── rvv: openfhe-install (barrett link-time injection) + barrett-rvv.o ────────
CXXFLAGS_RVV := $(CXXFLAGS_COMMON) \
    -I$(OPENFHE_RVV)/include/openfhe \
    -I$(OPENFHE_RVV)/include/openfhe/core \
    -I$(OPENFHE_RVV)/include/openfhe/pke \
    -I$(OPENFHE_RVV)/include/openfhe/binfhe \
    -I$(OPENFHE_RVV)/include/openfhe/cereal \
    -I$(KERNEL_ROOT)/automorph \
    -I$(KERNEL_ROOT)/decomp

CXXFLAGS_RVV_BASELINE := $(CXXFLAGS_COMMON) \
    -I$(OPENFHE_BASELINE)/include/openfhe \
    -I$(OPENFHE_BASELINE)/include/openfhe/core \
    -I$(OPENFHE_BASELINE)/include/openfhe/pke \
    -I$(OPENFHE_BASELINE)/include/openfhe/binfhe \
    -I$(OPENFHE_BASELINE)/include/openfhe/cereal \
    -I$(KERNEL_ROOT)/automorph \
    -I$(KERNEL_ROOT)/decomp

LDFLAGS_RVV_PRE := \
    -L$(OPENFHE_RVV)/lib \
    -L$(LIBSTDCXX)

LDFLAGS_RVV_POST := \
    -Wl,--start-group \
      -lOPENFHEpke_static -lOPENFHEbinfhe_static -lOPENFHEcore_static \
    -Wl,--end-group \
    $(BARRETT_RVV) $(BARRETT_SCALAR_RVV) $(MODADD_RVV) $(AUTOMORPH_RVV) $(DECOMP_RVV) \
    -static -lstdc++ -lm

LDFLAGS_RVV := $(LDFLAGS_RVV_PRE) $(LDFLAGS_RVV_POST)

LDFLAGS_RVV_BASELINE_PRE := \
    -L$(OPENFHE_BASELINE)/lib \
    -L$(LIBSTDCXX)

LDFLAGS_RVV_BASELINE_POST := \
    -Wl,--start-group \
      -lOPENFHEpke_static -lOPENFHEbinfhe_static -lOPENFHEcore_static \
    -Wl,--end-group \
    $(BARRETT_RVV) $(BARRETT_SCALAR_RVV) $(MODADD_RVV) $(AUTOMORPH_RVV) $(DECOMP_RVV) \
    -static -lstdc++ -lm

# Legacy benchmark targets keep their names, while all new simulation output is
# routed to runs/development/gem5/<run-id> by the canonical runner.
GEM5    = $(PROJECT_ROOT)/tools/gem5/run_gem5.sh --run --run-id legacy-$@ --workload
GEM5CFG :=

SRCS         := bench_rotate.cpp bench_pmul.cpp bench_add.cpp bench_matvec.cpp
BINS_SCALAR  := $(SRCS:%.cpp=bin/small/%)
BINS_RVV     := $(SRCS:%.cpp=bin/small_rvv/%)

bin/small/probe_fastks_params: probe_fastks_params.cpp common.h
	mkdir -p bin/small
	$(CXX) $(CXXFLAGS_SCALAR) $(SMALL_FLAGS) $< $(LDFLAGS_SCALAR) -o $@

bin/smoke_rvv/bench_pmul_fused_smoke: bench_pmul_fused_smoke.cpp common.h
	mkdir -p bin/smoke_rvv
	$(CXX) $(CXXFLAGS_RVV) $< $(NTT_OBJ) $(AUTOMORPH_NAIVE_RVV) $(LDFLAGS_RVV) -o $@

# ── TFHE binfhe includes (no CKKS-specific flags needed) ─────────────────────
CXXFLAGS_SCALAR_BINFHE := $(CXXFLAGS_COMMON) \
    -I$(OPENFHE_SCALAR)/include/openfhe \
    -I$(OPENFHE_SCALAR)/include/openfhe/core \
    -I$(OPENFHE_SCALAR)/include/openfhe/binfhe \
    -I$(OPENFHE_SCALAR)/include/openfhe/cereal

CXXFLAGS_RVV_BINFHE := $(CXXFLAGS_COMMON) \
    -I$(OPENFHE_RVV)/include/openfhe \
    -I$(OPENFHE_RVV)/include/openfhe/core \
    -I$(OPENFHE_RVV)/include/openfhe/binfhe \
    -I$(OPENFHE_RVV)/include/openfhe/cereal

# automorph_naive_rvv.o: libOPENFHEcore_static.a was compiled with older poly-impl.h
# that references automorph_naive_rvv. TFHE doesn't call AutomorphismTransform so the
# COMDAT override in the benchmark .cpp doesn't fire; we must satisfy the symbol directly.
AUTOMORPH_NAIVE_RVV     := $(KERNEL_ROOT)/automorph/bin/automorph_naive_rvv.o
BATCH_NTT_RVV           := $(KERNEL_ROOT)/ntt/bin/batch_ntt_rvv.o
J_VEC_NTT_RVV           := $(KERNEL_ROOT)/ntt/bin/ntt_j_vec_rvv.o
SIGNED_DECOMP_RVV       := $(KERNEL_ROOT)/decomp/bin/signed_decomp_rvv.o
SIGNED_DECOMP_OVERRIDE  := $(KERNEL_ROOT)/decomp/bin/signed_decomp_rvv_override.o

# TFHE only needs NTT + Barrett VV + ModAdd + automorph stub; no DECOMP_OVERRIDE needed
LDFLAGS_RVV_BINFHE := $(LDFLAGS_RVV_PRE) \
    -Wl,--start-group \
      -lOPENFHEpke_static -lOPENFHEbinfhe_static -lOPENFHEcore_static \
    -Wl,--end-group \
    $(BARRETT_RVV) $(BARRETT_SCALAR_RVV) $(MODADD_RVV) $(AUTOMORPH_NAIVE_RVV) \
    -static -lstdc++ -lm

# ── profile: RVV + PROFILE_CYCLES instrumentation ────────────────────────────
NTT_PROF              := $(KERNEL_ROOT)/ntt/bin/ntt_rvv_prof.o
BARRETT_PROF          := $(KERNEL_ROOT)/pmul/bin/barrett_rvv_prof.o
BARRETT_SCALAR_PROF   := $(KERNEL_ROOT)/pmul/bin/barrett_scalar_rvv_prof.o
MODADD_PROF           := $(KERNEL_ROOT)/pmul/bin/modadd_rvv_prof.o
AUTOMORPH_PROF        := $(KERNEL_ROOT)/automorph/bin/automorph_precomp_rvv_prof.o
AUTOMORPH_NAIVE_PROF  := $(KERNEL_ROOT)/automorph/bin/automorph_naive_rvv_prof.o
DECOMP_PROF           := $(KERNEL_ROOT)/decomp/bin/switch_crt_basis_rvv_prof.o
KEYSWITCH_PROF        := $(KERNEL_ROOT)/decomp/bin/keyswitch_prof_override.o
MODDOWN_PROF_OVERRIDE := $(KERNEL_ROOT)/decomp/bin/dcrtpoly_approx_moddown_prof_override.o
KEYSWITCH_LAYOUT_PROBE := $(KERNEL_ROOT)/decomp/bin/keyswitch_layout_probe_prof.o
KEYSWITCH_LAYOUT_PROBE_SCALAR := $(KERNEL_ROOT)/decomp/bin/keyswitch_layout_probe_scalar.o
PROFILE_RUNTIME        := bin/profile/profile_runtime.o
PROFILE_LEAF_OBJECTS   := $(NTT_PROF) $(BARRETT_PROF) $(BARRETT_SCALAR_PROF) \
                          $(MODADD_PROF) $(AUTOMORPH_PROF) $(AUTOMORPH_NAIVE_PROF) \
                          $(DECOMP_PROF)

CXXFLAGS_PROFILE := $(CXXFLAGS_RVV) -DPROFILE_CYCLES
CFLAGS_PROFILE := \
    --target=riscv64-linux-gnu \
    -march=rv64gcv -mabi=lp64d \
    -fuse-ld=lld \
    --sysroot=/usr/riscv64-linux-gnu \
    -O3 -std=c11 -DPROFILE_CYCLES \
    -I$(KERNEL_ROOT)/automorph \
    -I$(KERNEL_ROOT)/decomp

LDFLAGS_PROFILE_PRE := \
    -L$(OPENFHE_RVV)/lib \
    -L$(LIBSTDCXX)

LDFLAGS_PROFILE_POST := \
    -Wl,--start-group \
      -lOPENFHEpke_static -lOPENFHEbinfhe_static -lOPENFHEcore_static \
    -Wl,--end-group \
    $(BARRETT_PROF) $(BARRETT_SCALAR_PROF) $(MODADD_PROF) $(AUTOMORPH_PROF) $(DECOMP_PROF) \
    -static -lstdc++ -lm

LDFLAGS_PROFILE := $(LDFLAGS_PROFILE_PRE) $(LDFLAGS_PROFILE_POST)

# Build all profile objects from source.  Older profiles used prebuilt objects,
# which made it too easy to run a benchmark with a stale counter layout.
$(NTT_PROF): $(KERNEL_ROOT)/ntt/ntt-rvv.cpp $(KERNEL_ROOT)/automorph/profile_counters.h
	mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS_PROFILE) -c $< -o $@

$(BARRETT_PROF): $(KERNEL_ROOT)/pmul/barrett_rvv.c $(KERNEL_ROOT)/automorph/profile_counters.h
	mkdir -p $(dir $@)
	clang $(CFLAGS_PROFILE) -c $< -o $@

$(BARRETT_SCALAR_PROF): $(KERNEL_ROOT)/pmul/barrett_scalar_rvv.c $(KERNEL_ROOT)/automorph/profile_counters.h
	mkdir -p $(dir $@)
	clang $(CFLAGS_PROFILE) -c $< -o $@

$(MODADD_PROF): $(KERNEL_ROOT)/pmul/modadd_rvv.c $(KERNEL_ROOT)/automorph/profile_counters.h
	mkdir -p $(dir $@)
	clang $(CFLAGS_PROFILE) -c $< -o $@

$(AUTOMORPH_PROF): $(KERNEL_ROOT)/automorph/automorph_precomp_rvv.c $(KERNEL_ROOT)/automorph/profile_counters.h
	mkdir -p $(dir $@)
	clang $(CFLAGS_PROFILE) -c $< -o $@

$(AUTOMORPH_NAIVE_PROF): $(KERNEL_ROOT)/automorph/automorph_naive_rvv_backup.c $(KERNEL_ROOT)/automorph/profile_counters.h
	mkdir -p $(dir $@)
	clang $(CFLAGS_PROFILE) -c $< -o $@

$(DECOMP_PROF): $(KERNEL_ROOT)/decomp/switch_crt_basis_rvv.c $(KERNEL_ROOT)/automorph/profile_counters.h
	mkdir -p $(dir $@)
	clang $(CFLAGS_PROFILE) -c $< -o $@

$(KEYSWITCH_PROF): $(KERNEL_ROOT)/decomp/keyswitch_prof_override.cpp $(KERNEL_ROOT)/automorph/profile_counters.h
	mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS_PROFILE) -c $< -o $@

$(MODDOWN_PROF_OVERRIDE): $(KERNEL_ROOT)/decomp/dcrtpoly_approx_moddown_prof_override.cpp $(KERNEL_ROOT)/automorph/profile_counters.h
	mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS_PROFILE) -c $< -o $@

$(PROFILE_RUNTIME): profile_runtime.cpp $(KERNEL_ROOT)/automorph/profile_counters.h
	mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS_PROFILE) -c $< -o $@

bin/profile/bench_ks_profile: bench_ks_profile.cpp common.h $(KEYSWITCH_PROF) $(MODDOWN_PROF_OVERRIDE) $(PROFILE_RUNTIME) $(PROFILE_LEAF_OBJECTS)
	mkdir -p bin/profile
	$(CXX) $(CXXFLAGS_PROFILE) $(SMALL_FLAGS) $< $(PROFILE_RUNTIME) $(NTT_PROF) $(LDFLAGS_PROFILE_PRE) $(KEYSWITCH_PROF) $(MODDOWN_PROF_OVERRIDE) $(DECOMP_OVERRIDE) $(AUTOMORPH_NAIVE_PROF) -Wl,--allow-multiple-definition $(LDFLAGS_PROFILE_POST) -o $@

bin/profile/bench_ks_layout_probe: bench_ks_profile.cpp common.h $(KEYSWITCH_LAYOUT_PROBE) $(PROFILE_RUNTIME) $(PROFILE_LEAF_OBJECTS)
	mkdir -p bin/profile
	$(CXX) $(CXXFLAGS_PROFILE) -DFASTKS_LAYOUT_PROBE $(SMALL_FLAGS) $< $(PROFILE_RUNTIME) $(NTT_PROF) $(LDFLAGS_PROFILE_PRE) $(KEYSWITCH_LAYOUT_PROBE) $(DECOMP_OVERRIDE) -Wl,--allow-multiple-definition $(LDFLAGS_PROFILE_POST) -o $@

bin/profile/bench_matvec_profile: bench_matvec_profile.cpp common.h $(KEYSWITCH_PROF) $(MODDOWN_PROF_OVERRIDE) $(PROFILE_RUNTIME) $(PROFILE_LEAF_OBJECTS)
	mkdir -p bin/profile
	$(CXX) $(CXXFLAGS_PROFILE) $(SMALL_FLAGS) $< $(PROFILE_RUNTIME) $(NTT_PROF) $(LDFLAGS_PROFILE_PRE) $(KEYSWITCH_PROF) $(MODDOWN_PROF_OVERRIDE) $(DECOMP_OVERRIDE) $(AUTOMORPH_NAIVE_PROF) -Wl,--allow-multiple-definition $(LDFLAGS_PROFILE_POST) -o $@

# Versioned output permits building the next profiler while a long gem5 run is
# still executing an older binary at the canonical path.
bin/profile/bench_matvec_profile_v1: bench_matvec_profile.cpp common.h $(KEYSWITCH_PROF) $(MODDOWN_PROF_OVERRIDE) $(PROFILE_RUNTIME) $(PROFILE_LEAF_OBJECTS)
	mkdir -p bin/profile
	$(CXX) $(CXXFLAGS_PROFILE) $(SMALL_FLAGS) $< $(PROFILE_RUNTIME) $(NTT_PROF) $(LDFLAGS_PROFILE_PRE) $(KEYSWITCH_PROF) $(MODDOWN_PROF_OVERRIDE) $(DECOMP_OVERRIDE) -Wl,--allow-multiple-definition $(LDFLAGS_PROFILE_POST) -o $@

bin/profile/bench_ks_layout_probe_scalar: bench_ks_profile.cpp common.h $(KEYSWITCH_LAYOUT_PROBE_SCALAR)
	mkdir -p bin/profile
	$(CXX) $(CXXFLAGS_SCALAR) -I$(KERNEL_ROOT)/automorph -DFASTKS_LAYOUT_PROBE -DFASTKS_LAYOUT_PROBE_REDUCE $(SMALL_FLAGS) $< $(KEYSWITCH_LAYOUT_PROBE_SCALAR) -Wl,--allow-multiple-definition $(LDFLAGS_SCALAR) -o $@

run_profile: bin/profile/bench_ks_profile
	$(GEM5) $(GEM5CFG) $<

run_matvec_profile: bin/profile/bench_matvec_profile
	$(GEM5) $(GEM5CFG) $< matvec_data_rvv

.PHONY: all small small_rvv run_scalar_pmul run_scalar_rotate run_rvv_pmul run_baseline_pmul run_rvv_rotate run_scalar_add run_rvv_add run_profile run_matvec_profile run_scalar_blindrotate run_rvv_blindrotate clean

all: small small_rvv

small: $(BINS_SCALAR)

small_rvv: $(BINS_RVV)

bin/small/%: %.cpp common.h
	mkdir -p bin/small
	$(CXX) $(CXXFLAGS_SCALAR) $(SMALL_FLAGS) $< $(NTT_OBJ) $(LDFLAGS_SCALAR) -o $@

bin/small_rvv/%: %.cpp common.h
	mkdir -p bin/small_rvv
	$(CXX) $(CXXFLAGS_RVV) $(SMALL_FLAGS) $< $(NTT_OBJ) $(LDFLAGS_RVV_PRE) $(DECOMP_OVERRIDE) $(LDFLAGS_RVV_POST) -o $@

bin/small_baseline/bench_pmul: bench_pmul.cpp common.h
	mkdir -p bin/small_baseline
	$(CXX) $(CXXFLAGS_RVV_BASELINE) $(SMALL_FLAGS) $< $(NTT_OBJ) $(LDFLAGS_RVV_BASELINE_PRE) $(DECOMP_OVERRIDE) $(LDFLAGS_RVV_BASELINE_POST) -o $@

AB_FLAGS := -DRING_DIM=256 -DBATCH_SIZE=8 -DMULT_DEPTH=1 -DSCALE_MOD=40 -DSKIP_EVALMULT_KEYGEN

bin/ab_fused/bench_pmul: bench_pmul.cpp common.h
	mkdir -p bin/ab_fused
	$(CXX) $(CXXFLAGS_RVV) $(AB_FLAGS) $< $(NTT_OBJ) $(LDFLAGS_RVV_PRE) $(DECOMP_OVERRIDE) $(LDFLAGS_RVV_POST) -o $@

bin/ab_baseline/bench_pmul: bench_pmul.cpp common.h
	mkdir -p bin/ab_baseline
	$(CXX) $(CXXFLAGS_RVV_BASELINE) $(AB_FLAGS) $< $(NTT_OBJ) $(LDFLAGS_RVV_BASELINE_PRE) $(DECOMP_OVERRIDE) $(LDFLAGS_RVV_BASELINE_POST) -o $@

run_scalar_pmul: bin/small/bench_pmul
	$(GEM5) $(GEM5CFG) $<

run_scalar_rotate: bin/small/bench_rotate
	$(GEM5) $(GEM5CFG) $<

run_rvv_pmul: bin/small_rvv/bench_pmul
	$(GEM5) $(GEM5CFG) $<

run_baseline_pmul: bin/small_baseline/bench_pmul
	$(GEM5) $(GEM5CFG) $<

run_rvv_rotate: bin/small_rvv/bench_rotate
	$(GEM5) $(GEM5CFG) $<

run_scalar_add: bin/small/bench_add
	$(GEM5) $(GEM5CFG) $<

run_rvv_add: bin/small_rvv/bench_add
	$(GEM5) $(GEM5CFG) $<

run_scalar_matvec: bin/small/bench_matvec
	$(GEM5) $(GEM5CFG) $<

run_rvv_matvec: bin/small_rvv/bench_matvec
	$(GEM5) $(GEM5CFG) $<

# ── Split MatVec: KeyGen on host (qemu), measured MatVec in gem5 ──────────────
# Phase 1 (gen): run the RISC-V keygen+serialize binary under qemu-user — fast,
#                functional emulation only. Produces matvec_data_{scalar,rvv}/.
# Phase 2 (load): gem5 deserializes and times ONLY the BSGS MatVec kernel.
QEMU ?= qemu-riscv64-static

# Generate serialized context+keys+ct (run on host via qemu, NOT gem5)
gen_scalar_matvec: bin/small/gen_matvec_data
	mkdir -p matvec_data_scalar
	$(QEMU) $< matvec_data_scalar

gen_rvv_matvec: bin/small_rvv/gen_matvec_data
	mkdir -p matvec_data_rvv
	$(QEMU) $< matvec_data_rvv

# Time the measured MatVec in gem5 (requires gen_* to have produced the data)
run_scalar_matvec_load: bin/small/bench_matvec_load
	$(GEM5) $(GEM5CFG) $< matvec_data_scalar

run_rvv_matvec_load: bin/small_rvv/bench_matvec_load
	$(GEM5) $(GEM5CFG) $< matvec_data_rvv

# ── TFHE BlindRotate benchmarks ───────────────────────────────────────────────
bin/small/bench_blindrotate: bench_blindrotate.cpp
	mkdir -p bin/small
	$(CXX) $(CXXFLAGS_SCALAR_BINFHE) $< $(NTT_OBJ) $(LDFLAGS_SCALAR) -o $@

bin/small_rvv/bench_blindrotate: bench_blindrotate.cpp
	mkdir -p bin/small_rvv
	$(CXX) $(CXXFLAGS_RVV_BINFHE) $< $(NTT_OBJ) $(LDFLAGS_RVV_BINFHE) -o $@

run_scalar_blindrotate: bin/small/bench_blindrotate
	$(GEM5) $(GEM5CFG) $<

run_rvv_blindrotate: bin/small_rvv/bench_blindrotate
	$(GEM5) $(GEM5CFG) $<

bin/small/bench_tfhe_core: bench_tfhe_core.cpp
	mkdir -p bin/small
	$(CXX) $(CXXFLAGS_SCALAR_BINFHE) $< $(NTT_OBJ) $(LDFLAGS_SCALAR) -o $@

bin/small_rvv/bench_tfhe_core: bench_tfhe_core.cpp
	mkdir -p bin/small_rvv
	$(CXX) $(CXXFLAGS_RVV_BINFHE) $< $(NTT_OBJ) $(LDFLAGS_RVV_BINFHE) -o $@

run_scalar_tfhe_core: bin/small/bench_tfhe_core
	$(GEM5) $(GEM5CFG) $<

run_rvv_tfhe_core: bin/small_rvv/bench_tfhe_core
	$(GEM5) $(GEM5CFG) $<

# batch NTT benchmark (RVV only — measures batch vs sequential on same binary)
bin/small_rvv/bench_tfhe_batch_ntt: bench_tfhe_batch_ntt.cpp $(BATCH_NTT_RVV)
	mkdir -p bin/small_rvv
	$(CXX) $(CXXFLAGS_RVV_BINFHE) \
	    -I$(KERNEL_ROOT)/ntt \
	    $< $(NTT_OBJ) $(BATCH_NTT_RVV) \
	    $(LDFLAGS_RVV_BINFHE) -o $@

run_rvv_batch_ntt: bin/small_rvv/bench_tfhe_batch_ntt
	$(GEM5) $(GEM5CFG) $<

# j-vec NTT benchmark (RVV): Korn-Lambiote vs j-vec DIT on N=1024
bin/small_rvv/bench_ntt_j_vec: bench_ntt_j_vec.cpp $(J_VEC_NTT_RVV)
	mkdir -p bin/small_rvv
	$(CXX) $(CXXFLAGS_RVV_BINFHE) \
	    -I$(KERNEL_ROOT)/ntt \
	    $< $(NTT_OBJ) $(J_VEC_NTT_RVV) \
	    $(LDFLAGS_RVV_BINFHE) -o $@

run_rvv_ntt_j_vec: bin/small_rvv/bench_ntt_j_vec
	$(GEM5) $(GEM5CFG) $<

# ── SignedDigitDecompose benchmark ──────────────────────────────────────────
# Scalar vs RVV kernel, standalone (no OpenFHE decompose integration needed)
bin/small_rvv/bench_signed_decomp: bench_signed_decomp.cpp $(SIGNED_DECOMP_RVV)
	mkdir -p bin/small_rvv
	$(CXX) $(CXXFLAGS_RVV_BINFHE) \
	    -I$(KERNEL_ROOT)/decomp \
	    $< $(NTT_OBJ) $(SIGNED_DECOMP_RVV) \
	    $(LDFLAGS_RVV_BINFHE) -o $@

run_rvv_signed_decomp: bin/small_rvv/bench_signed_decomp
	$(GEM5) $(GEM5CFG) $<

# RVV TFHE core with SignedDigitDecompose overridden (--allow-multiple-definition)
bin/small_rvv/bench_tfhe_core_decomp: bench_tfhe_core.cpp $(SIGNED_DECOMP_OVERRIDE) $(SIGNED_DECOMP_RVV)
	mkdir -p bin/small_rvv
	$(CXX) $(CXXFLAGS_RVV_BINFHE) \
	    -I$(KERNEL_ROOT)/decomp \
	    $< $(NTT_OBJ) \
	    $(SIGNED_DECOMP_OVERRIDE) $(SIGNED_DECOMP_RVV) \
	    $(LDFLAGS_RVV_BINFHE) \
	    -Wl,--allow-multiple-definition \
	    -o $@

run_rvv_tfhe_core_decomp: bin/small_rvv/bench_tfhe_core_decomp
	$(GEM5) $(GEM5CFG) $<

clean:
	rm -rf bin
