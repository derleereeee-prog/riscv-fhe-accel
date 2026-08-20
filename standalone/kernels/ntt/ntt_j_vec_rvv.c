/*
 * J-dimension vectorized NTT for small N (N=512/1024, VLEN=512).
 *
 * Root cause of Korn-Lambiote's 1.00x speedup at N=1024:
 *   All output writes use vsse64 (strided store, stride=16).
 *   For N=1024: only 64 vector iterations/stage → strided-store overhead
 *   equals SIMD benefit → net 1.00×.
 *
 * This implementation vectorizes along the j (twiddle factor index) dimension
 * instead of across multiple polynomials (batch NTT).
 *
 * For stage m, butterfly positions j=jb..jb+vl-1 at a given k-offset ko:
 *   U = data[ko+jb .. ko+jb+vl-1]    — unit-stride ✓
 *   V = data[ko+jb+m .. ko+jb+m+vl-1] — unit-stride ✓
 *   W = W_table[m+jb .. m+jb+vl-1]   — unit-stride ✓
 * → All loads/stores are unit-stride for m >= vl=8.
 * → For m < vl: use vl=m (2-wide at m=2, 4-wide at m=4, scalar at m=1).
 *
 * Twiddle table indexing: W[m+j], same convention as OpenFHE/Korn-Lambiote.
 * Must be verified for correctness against poly.SetFormat() reference.
 */

#include <riscv_vector.h>
#include <stdint.h>

#define VL_MAX 8   /* VLEN=512, eew=64: max 8 elements per register */

/* Shoup modular multiply: returns (a * b) mod Q using precomputed b_precon */
#define SHOUP_MUL(v_a, v_b, v_bp, v_Q, vl)                             \
    __riscv_vsub_vv_i64m1(                                              \
        __riscv_vmul_vv_i64m1(v_a, v_b, vl),                           \
        __riscv_vmul_vv_i64m1(__riscv_vmulh_vv_i64m1(v_a, v_bp, vl),  \
                              v_Q, vl), vl)

/* Conditional add Q if result is negative (for signed representation) */
#define FIX_NEG(v_r, v_Q, vl)                                               \
    __riscv_vadd_vv_i64m1_mu(__riscv_vmslt_vx_i64m1_b64(v_r, 0, vl),       \
                              v_r, v_r, v_Q, vl)

/* Conditional sub Q if result >= Q (unsigned overflow detection) */
#define FIX_OVF(v_r, v_Q, vl)                                               \
    __riscv_vsub_vv_i64m1_mu(                                               \
        __riscv_vmsgeu_vv_u64m1_b64(                                         \
            __riscv_vreinterpret_v_i64m1_u64m1(v_r),                         \
            __riscv_vreinterpret_v_i64m1_u64m1(v_Q), vl),                    \
        v_r, v_r, v_Q, vl)

/* Conditional add Q if U < V (unsigned underflow detection) */
#define FIX_UNF(v_r, v_U, v_V, v_Q, vl)                                     \
    __riscv_vadd_vv_i64m1_mu(                                               \
        __riscv_vmsltu_vv_u64m1_b64(                                         \
            __riscv_vreinterpret_v_i64m1_u64m1(v_U),                         \
            __riscv_vreinterpret_v_i64m1_u64m1(v_V), vl),                    \
        v_r, v_r, v_Q, vl)

/*
 * Forward NTT: Standard Cooley-Tukey DIT, in-place.
 * Twiddle indexing: W[m+j] for stage m, butterfly position j.
 */
void ntt_j_vec_forward_rvv(
    uint64_t       *data,   /* N-element array, modified in-place */
    uint32_t        N,
    uint64_t        Q,
    const uint64_t *W,      /* rootOfUnityTable[0..N] */
    const uint64_t *Wp      /* preconRootOfUnityTable (Shoup) */
) {
    vint64m1_t v_Q = __riscv_vmv_v_x_i64m1((int64_t)Q, VL_MAX);

    for (uint32_t m = 1; m < N; m <<= 1) {
        size_t   vl   = (m >= VL_MAX) ? (size_t)VL_MAX : (size_t)m;
        uint32_t span = m << 1;

        for (uint32_t jb = 0; jb < m; jb += (uint32_t)vl) {
            /* Load vl twiddle factors — unit-stride */
            vint64m1_t v_W  = __riscv_vle64_v_i64m1(
                (const int64_t *)(W  + m + jb), vl);
            vint64m1_t v_Wp = __riscv_vle64_v_i64m1(
                (const int64_t *)(Wp + m + jb), vl);

            for (uint32_t ko = 0; ko < N; ko += span) {
                /* Unit-stride loads */
                vint64m1_t v_U = __riscv_vle64_v_i64m1(
                    (const int64_t *)(data + ko + jb), vl);
                vint64m1_t v_V = __riscv_vle64_v_i64m1(
                    (const int64_t *)(data + ko + jb + m), vl);

                /* v_WV = v_V * v_W mod Q (Shoup) */
                vint64m1_t v_WV = SHOUP_MUL(v_V, v_W, v_Wp, v_Q, vl);
                v_WV = FIX_NEG(v_WV, v_Q, vl);

                /* Butterfly: R0 = U + WV, R1 = U - WV (both mod Q) */
                vint64m1_t v_R0 = __riscv_vadd_vv_i64m1(v_U, v_WV, vl);
                v_R0 = FIX_OVF(v_R0, v_Q, vl);

                vint64m1_t v_R1 = __riscv_vsub_vv_i64m1(v_U, v_WV, vl);
                v_R1 = FIX_UNF(v_R1, v_U, v_WV, v_Q, vl);

                /* Unit-stride stores */
                __riscv_vse64_v_i64m1((int64_t *)(data + ko + jb),     v_R0, vl);
                __riscv_vse64_v_i64m1((int64_t *)(data + ko + jb + m), v_R1, vl);
            }
        }
    }
}

/*
 * Inverse NTT: Gentleman-Sande DIF, in-place, followed by N^{-1} scaling.
 * Twiddle indexing: Wi[m+j] for stage m, butterfly position j.
 */
void ntt_j_vec_inverse_rvv(
    uint64_t       *data,
    uint32_t        N,
    uint64_t        Q,
    const uint64_t *Wi,             /* rootOfUnityInverseTable[0..N] */
    const uint64_t *Wip,            /* precon inverse table */
    uint64_t        cycloInv,       /* N^{-1} mod Q */
    uint64_t        preconCycloInv  /* floor(cycloInv * 2^64 / Q) */
) {
    vint64m1_t v_Q = __riscv_vmv_v_x_i64m1((int64_t)Q, VL_MAX);

    /* GS DIF: m from N/2 down to 1 */
    for (uint32_t m = N >> 1; m >= 1; m >>= 1) {
        size_t   vl   = (m >= VL_MAX) ? (size_t)VL_MAX : (size_t)m;
        uint32_t span = m << 1;

        for (uint32_t jb = 0; jb < m; jb += (uint32_t)vl) {
            vint64m1_t v_W  = __riscv_vle64_v_i64m1(
                (const int64_t *)(Wi  + m + jb), vl);
            vint64m1_t v_Wp = __riscv_vle64_v_i64m1(
                (const int64_t *)(Wip + m + jb), vl);

            for (uint32_t ko = 0; ko < N; ko += span) {
                vint64m1_t v_U = __riscv_vle64_v_i64m1(
                    (const int64_t *)(data + ko + jb), vl);
                vint64m1_t v_V = __riscv_vle64_v_i64m1(
                    (const int64_t *)(data + ko + jb + m), vl);

                /* GS butterfly: R0 = U + V, R1 = (U - V) * W */
                vint64m1_t v_R0 = __riscv_vadd_vv_i64m1(v_U, v_V, vl);
                v_R0 = FIX_OVF(v_R0, v_Q, vl);

                vint64m1_t v_diff = __riscv_vsub_vv_i64m1(v_U, v_V, vl);
                v_diff = FIX_UNF(v_diff, v_U, v_V, v_Q, vl);

                vint64m1_t v_R1 = SHOUP_MUL(v_diff, v_W, v_Wp, v_Q, vl);
                v_R1 = FIX_NEG(v_R1, v_Q, vl);

                __riscv_vse64_v_i64m1((int64_t *)(data + ko + jb),     v_R0, vl);
                __riscv_vse64_v_i64m1((int64_t *)(data + ko + jb + m), v_R1, vl);
            }
        }
    }

    /* Multiply all N coefficients by N^{-1} mod Q */
    vint64m1_t v_inv  = __riscv_vmv_v_x_i64m1((int64_t)cycloInv,      VL_MAX);
    vint64m1_t v_invp = __riscv_vmv_v_x_i64m1((int64_t)preconCycloInv, VL_MAX);
    for (uint32_t i = 0; i < N; i += VL_MAX) {
        vint64m1_t v_x = __riscv_vle64_v_i64m1(
            (const int64_t *)(data + i), VL_MAX);
        vint64m1_t v_r = SHOUP_MUL(v_x, v_inv, v_invp, v_Q, VL_MAX);
        v_r = FIX_NEG(v_r, v_Q, VL_MAX);
        __riscv_vse64_v_i64m1((int64_t *)(data + i), v_r, VL_MAX);
    }
}
