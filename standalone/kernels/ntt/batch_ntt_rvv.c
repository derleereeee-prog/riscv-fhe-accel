/*
 * Batch NTT/INTT for B=8 independent polynomials simultaneously.
 *
 * Data layout (interleaved): batch[j*8 + b] = coefficient j of polynomial b.
 *
 * Key advantage over ntt_korn_lambiote_vector:
 *   All loads/stores are UNIT-STRIDE (vle64/vse64).
 *   Korn-Lambiote uses STRIDED stores (vsse64 stride=16), which are as slow
 *   as 8 scalar stores in gem5, cancelling the SIMD benefit for small N.
 *
 * For N=1024, B=8:
 *   - Each inner-loop iteration processes 8 butterfly pairs (one per poly)
 *   - Same twiddle factor W for all 8 (broadcast from scalar)
 *   - Total vector iterations = N/2 * log2(N) = 5120 (same count as single NTT)
 *   - But all stores are unit-stride -> no strided-store penalty
 *
 * Twiddle factor indexing: standard Cooley-Tukey W[m + j] (matches OpenFHE).
 */

#include <riscv_vector.h>
#include <stdint.h>

#define BATCH 8  /* must equal vl for LMUL=1, VLEN=512, eew=64 */

/* Forward NTT (Cooley-Tukey DIT, in-place, interleaved) */
void batch_ntt8_forward_rvv(
    uint64_t *batch,           /* B*N interleaved, modified in-place */
    uint32_t  N,               /* polynomial degree */
    uint64_t  Q,               /* modulus */
    const uint64_t *W,         /* rootOfUnityTable[0..N], W[m+j] indexing */
    const uint64_t *Wp         /* preconRootOfUnityTable (Shoup precomputed) */
) {
    const size_t vl = BATCH;
    vint64m1_t v_Q = __riscv_vmv_v_x_i64m1((int64_t)Q, vl);

    for (uint32_t m = 1; m < N; m <<= 1) {
        for (uint32_t j = 0; j < m; j++) {
            /* Same twiddle for all B polys at this butterfly position */
            vint64m1_t v_W  = __riscv_vmv_v_x_i64m1((int64_t)W[m + j], vl);
            vint64m1_t v_Wp = __riscv_vmv_v_x_i64m1((int64_t)Wp[m + j], vl);

            for (uint32_t k = j; k < N; k += (m << 1)) {
                /* Unit-stride loads: 8 consecutive elements = one per poly */
                vint64m1_t v_U = __riscv_vle64_v_i64m1(
                    (const int64_t *)(batch + k * BATCH), vl);
                vint64m1_t v_V = __riscv_vle64_v_i64m1(
                    (const int64_t *)(batch + (k + m) * BATCH), vl);

                /* Shoup modular multiply: v_WV = W * V mod Q */
                vint64m1_t v_q   = __riscv_vmulh_vv_i64m1(v_V, v_Wp, vl);
                vint64m1_t v_wv  = __riscv_vmul_vv_i64m1(v_V, v_W, vl);
                vint64m1_t v_qQ  = __riscv_vmul_vv_i64m1(v_q, v_Q, vl);
                vint64m1_t v_WV  = __riscv_vsub_vv_i64m1(v_wv, v_qQ, vl);
                /* Correct negative residues */
                vbool64_t neg = __riscv_vmslt_vx_i64m1_b64(v_WV, 0, vl);
                v_WV = __riscv_vadd_vv_i64m1_mu(neg, v_WV, v_WV, v_Q, vl);

                /* Butterfly: R0 = U + WV mod Q, R1 = U - WV mod Q */
                vint64m1_t v_R0 = __riscv_vadd_vv_i64m1(v_U, v_WV, vl);
                vbool64_t ov0 = __riscv_vmsgeu_vv_u64m1_b64(
                    __riscv_vreinterpret_v_i64m1_u64m1(v_R0),
                    __riscv_vreinterpret_v_i64m1_u64m1(v_Q), vl);
                v_R0 = __riscv_vsub_vv_i64m1_mu(ov0, v_R0, v_R0, v_Q, vl);

                vint64m1_t v_R1 = __riscv_vsub_vv_i64m1(v_U, v_WV, vl);
                vbool64_t un1 = __riscv_vmsltu_vv_u64m1_b64(
                    __riscv_vreinterpret_v_i64m1_u64m1(v_U),
                    __riscv_vreinterpret_v_i64m1_u64m1(v_WV), vl);
                v_R1 = __riscv_vadd_vv_i64m1_mu(un1, v_R1, v_R1, v_Q, vl);

                /* Unit-stride stores */
                __riscv_vse64_v_i64m1(
                    (int64_t *)(batch + k * BATCH), v_R0, vl);
                __riscv_vse64_v_i64m1(
                    (int64_t *)(batch + (k + m) * BATCH), v_R1, vl);
            }
        }
    }
}

/* Inverse NTT (Gentleman-Sande DIF, in-place, interleaved) */
void batch_ntt8_inverse_rvv(
    uint64_t *batch,
    uint32_t  N,
    uint64_t  Q,
    const uint64_t *Wi,    /* rootOfUnityInverseTable */
    const uint64_t *Wip,   /* precon inverse table */
    uint64_t  cycloInv,    /* N^{-1} mod Q */
    uint64_t  preconCycloInv
) {
    const size_t vl = BATCH;
    vint64m1_t v_Q = __riscv_vmv_v_x_i64m1((int64_t)Q, vl);

    /* Gentleman-Sande butterfly (decimation in frequency) */
    for (uint32_t m = N >> 1; m >= 1; m >>= 1) {
        for (uint32_t j = 0; j < m; j++) {
            vint64m1_t v_W  = __riscv_vmv_v_x_i64m1((int64_t)Wi[m + j], vl);
            vint64m1_t v_Wp = __riscv_vmv_v_x_i64m1((int64_t)Wip[m + j], vl);

            for (uint32_t k = j; k < N; k += (m << 1)) {
                vint64m1_t v_U = __riscv_vle64_v_i64m1(
                    (const int64_t *)(batch + k * BATCH), vl);
                vint64m1_t v_V = __riscv_vle64_v_i64m1(
                    (const int64_t *)(batch + (k + m) * BATCH), vl);

                vint64m1_t v_R0 = __riscv_vadd_vv_i64m1(v_U, v_V, vl);
                vbool64_t ov0 = __riscv_vmsgeu_vv_u64m1_b64(
                    __riscv_vreinterpret_v_i64m1_u64m1(v_R0),
                    __riscv_vreinterpret_v_i64m1_u64m1(v_Q), vl);
                v_R0 = __riscv_vsub_vv_i64m1_mu(ov0, v_R0, v_R0, v_Q, vl);

                vint64m1_t v_diff = __riscv_vsub_vv_i64m1(v_U, v_V, vl);
                vbool64_t un1 = __riscv_vmsltu_vv_u64m1_b64(
                    __riscv_vreinterpret_v_i64m1_u64m1(v_U),
                    __riscv_vreinterpret_v_i64m1_u64m1(v_V), vl);
                v_diff = __riscv_vadd_vv_i64m1_mu(un1, v_diff, v_diff, v_Q, vl);

                /* v_R1 = diff * W mod Q */
                vint64m1_t v_q   = __riscv_vmulh_vv_i64m1(v_diff, v_Wp, vl);
                vint64m1_t v_wv  = __riscv_vmul_vv_i64m1(v_diff, v_W, vl);
                vint64m1_t v_qQ  = __riscv_vmul_vv_i64m1(v_q, v_Q, vl);
                vint64m1_t v_R1  = __riscv_vsub_vv_i64m1(v_wv, v_qQ, vl);
                vbool64_t neg = __riscv_vmslt_vx_i64m1_b64(v_R1, 0, vl);
                v_R1 = __riscv_vadd_vv_i64m1_mu(neg, v_R1, v_R1, v_Q, vl);

                __riscv_vse64_v_i64m1(
                    (int64_t *)(batch + k * BATCH), v_R0, vl);
                __riscv_vse64_v_i64m1(
                    (int64_t *)(batch + (k + m) * BATCH), v_R1, vl);
            }
        }
    }

    /* Multiply all coefficients by N^{-1} mod Q */
    vint64m1_t v_ninv  = __riscv_vmv_v_x_i64m1((int64_t)cycloInv, vl);
    vint64m1_t v_ninvp = __riscv_vmv_v_x_i64m1((int64_t)preconCycloInv, vl);
    for (uint32_t k = 0; k < N; k++) {
        vint64m1_t v_x  = __riscv_vle64_v_i64m1(
            (const int64_t *)(batch + k * BATCH), vl);
        vint64m1_t v_q  = __riscv_vmulh_vv_i64m1(v_x, v_ninvp, vl);
        vint64m1_t v_wv = __riscv_vmul_vv_i64m1(v_x, v_ninv, vl);
        vint64m1_t v_qQ = __riscv_vmul_vv_i64m1(v_q, v_Q, vl);
        vint64m1_t v_r  = __riscv_vsub_vv_i64m1(v_wv, v_qQ, vl);
        vbool64_t neg = __riscv_vmslt_vx_i64m1_b64(v_r, 0, vl);
        v_r = __riscv_vadd_vv_i64m1_mu(neg, v_r, v_r, v_Q, vl);
        __riscv_vse64_v_i64m1((int64_t *)(batch + k * BATCH), v_r, vl);
    }
}
