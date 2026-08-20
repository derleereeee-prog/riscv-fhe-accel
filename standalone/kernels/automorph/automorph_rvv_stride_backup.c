#include <riscv_vector.h>
#include <stdlib.h>
#include "automorph.h"

// Strided variant of 2D HFAuto.
//
// Same algorithm as automorph_rvv.c but replaces indexed gather/scatter
// (vloxei64/vsoxei64 + precomputed byte-offset vectors) with strided
// load/store (vlse64/vsse64).  The column stride is always C * sizeof(uint64_t).
//
// Advantages over indexed version:
//   - No v_strides register needed; no vadd_vx per iteration.
//   - Hardware can detect the regular stride and optimize TLB/cache access.
//
// Known gem5 issue:
//   gem5 v24.1.0.2 has a bug with vsse64 when stride == page_size (4096 B).
//   For N=4096: C=512, stride = 512*8 = 4096 B = page size → vsse64 bug fires.
//   Other N values (8192, 16384, 32768) have stride > 4096 B and are unaffected.

#define AUTOMORPH_R 8
#define AUTOMORPH_R_MASK ((uint64_t)(AUTOMORPH_R - 1))

// Shared precomputed tables with automorph_rvv.c via static linkage.
// To avoid duplicate definitions, we redeclare them here as local statics.
static uint32_t  s_cached_k;
static uint32_t  s_cached_N;
static uint64_t  s_inv_idx_table[AUTOMORPH_R][AUTOMORPH_R];
static uint64_t *s_delta_arr   = NULL;
static uint64_t *s_colmap_arr  = NULL;

static void stride_precompute(uint32_t N, uint32_t k) {
    uint32_t C = N >> 3;

    if (s_delta_arr == NULL || s_cached_N != N) {
        free(s_delta_arr);
        free(s_colmap_arr);
        s_delta_arr  = (uint64_t *)malloc(C * sizeof(uint64_t));
        s_colmap_arr = (uint64_t *)malloc(C * sizeof(uint64_t));
    }

    uint64_t rowmap[AUTOMORPH_R];
    for (uint32_t i = 0; i < AUTOMORPH_R; i++)
        rowmap[i] = ((uint64_t)i * k) & AUTOMORPH_R_MASK;

    for (uint32_t d = 0; d < AUTOMORPH_R; d++)
        for (uint32_t i = 0; i < AUTOMORPH_R; i++)
            s_inv_idx_table[d][i] = rowmap[(i + AUTOMORPH_R - d) & AUTOMORPH_R_MASK];

    uint64_t C_mask  = (uint64_t)C - 1;
    uint32_t C_shift = 0;
    { uint32_t tmp = C; while (tmp >>= 1) C_shift++; }

    for (uint32_t j = 0; j < C; j++) {
        uint64_t jk     = (uint64_t)j * k;
        s_colmap_arr[j] = jk & C_mask;
        s_delta_arr[j]  = (jk >> C_shift) & AUTOMORPH_R_MASK;
    }

    s_cached_k = k;
    s_cached_N = N;
}

void automorph_rvv_stride(const uint64_t *src, uint64_t *dst, uint32_t N, uint32_t k) {
    if (k != s_cached_k || N != s_cached_N)
        stride_precompute(N, k);

    uint32_t   C      = N >> 3;
    ptrdiff_t  stride = (ptrdiff_t)C * sizeof(uint64_t); // bytes between rows
    size_t     vl     = __riscv_vsetvl_e64m1(AUTOMORPH_R); // always 8

    for (uint32_t j = 0; j < C; j++) {
        // Step 1: strided load of column j  (elements at src[j], src[j+C], ..., src[j+7C])
        vuint64m1_t v_col = __riscv_vlse64_v_u64m1(src + j, stride, vl);

        // Step 2: load precomputed inverse permutation for this delta
        vuint64m1_t v_idx = __riscv_vle64_v_u64m1(
                                s_inv_idx_table[s_delta_arr[j]], vl);

        // Step 3: row permutation: v_perm[i] = v_col[v_idx[i]]
        vuint64m1_t v_perm = __riscv_vrgather_vv_u64m1(v_col, v_idx, vl);

        // Step 4: strided store to column colmap[j]
        __riscv_vsse64_v_u64m1(dst + s_colmap_arr[j], stride, v_perm, vl);
    }
}
