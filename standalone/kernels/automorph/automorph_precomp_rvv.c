#include <riscv_vector.h>
#include <stdint.h>
#include "automorph.h"
#ifdef PROFILE_CYCLES
#include "profile_counters.h"
extern uint64_t g_prof_automorph;
#endif

// Precomp-based RVV automorphism gather.
//
// Uses the uint32_t permutation table already computed by OpenFHE's
// PrecomputeAutoMap: precomp[dst_j] = src_j.
//
// Access pattern:
//   precomp[]  — sequential read (always cache-friendly)
//   src[]      — random gather (N=4096: 32 KB fits in L1)
//   dst[]      — sequential write (always cache-friendly)
//
// LMUL=m2: 16 u64 elements per iteration vs 8 in the naive/2D versions.

void automorph_precomp_rvv(const uint64_t *src, uint64_t *dst,
                            const uint32_t *precomp, uint32_t N) {
#ifdef PROFILE_CYCLES
    uint64_t _t0 = _prof_rdcycle();
#endif
    uint32_t j = 0;
    while (j < N) {
        size_t vl = __riscv_vsetvl_e64m2(N - j);
        // Load uint32 source indices sequentially from precomp
        vuint32m1_t v_idx32 = __riscv_vle32_v_u32m1(precomp + j, vl);
        // Zero-extend to uint64 byte offsets (*8 = <<3)
        vuint64m2_t v_boff = __riscv_vzext_vf2_u64m2(v_idx32, vl);
        v_boff = __riscv_vsll_vx_u64m2(v_boff, 3, vl);
        // Indexed (gather) load from src
        vuint64m2_t v_data = __riscv_vloxei64_v_u64m2(src, v_boff, vl);
        // Sequential write to dst
        __riscv_vse64_v_u64m2(dst + j, v_data, vl);
        j += vl;
    }
#ifdef PROFILE_CYCLES
    const uint64_t elapsed = _prof_rdcycle() - _t0;
    g_prof_automorph += elapsed;
    prof_record_leaf(PROF_LEAF_AUTOMORPH, elapsed, N);
#endif
}
