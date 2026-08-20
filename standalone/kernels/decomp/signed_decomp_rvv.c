/*
 * signed_decomp_rvv.c
 *
 * RVV implementation of TFHE CGGI signed digit decomposition (gadget decompose).
 *
 * Mirrors RingGSWAccumulator::SignedDigitDecompose (rgsw-acc.cpp line 54).
 *
 * Algorithm per coefficient k, for two polys (ct0, ct1) simultaneously:
 *   1. Center: d = t < Q/2 ? t : t - Q         (signed [-Q/2, Q/2))
 *   2. Discard first digit (approximate decompose):
 *        r  = arithmetic_sign_extend(d, gBits)  ← low gBits as signed int
 *        d  = (d - r) >> gBits                  ← arithmetic right shift
 *   3. Main loop (digitsG2/2 pairs):
 *        r  = sign_extend(d, gBits)
 *        d  = (d - r) >> gBits                  ← arithmetic
 *        if r < 0: r += Q
 *        output[dd + 0][k] += r0               ← ct0's digit → even slots
 *        output[dd + 1][k] += r1               ← ct1's digit → odd slots
 *
 * All N elements of each step are vectorized; the digit iterations are serial
 * (carry dependency: each digit pass uses the remainder from the previous).
 *
 * Parameters (STD128): N=1024, Q≈2^27, gBits=9, digitsG2=4.
 */

#include <riscv_vector.h>
#include <stdint.h>
#include <string.h>

/*
 * signed_decomp_rvv_u64
 *
 * ct0[N], ct1[N]: raw uint64_t coefficients in [0, Q)
 * scratch0[N], scratch1[N]: working buffers (modified in-place, caller-allocated)
 * output[digitsG2][N]: pre-initialized (OpenFHE initializes to zero)
 * Q: ring modulus (uint64_t)
 * gBits: log2(baseG), e.g. 9 for baseG=512
 * digitsG2: (digitsG-1)*2, e.g. 4 for STD128
 */
void signed_decomp_rvv_u64(
    const uint64_t *ct0,
    const uint64_t *ct1,
    uint64_t       *scratch0,
    uint64_t       *scratch1,
    uint64_t      **output,
    uint32_t        N,
    uint64_t        Q,
    uint32_t        gBits,
    uint32_t        digitsG2
) {
    const uint32_t shift  = 64 - gBits;  /* e.g. 55 for gBits=9 */
    const uint64_t QHalf  = Q >> 1;
    const int64_t  Q_int  = (int64_t)Q;

    /* ------------------------------------------------------------------ *
     * Step 1 + 2: center and discard first digit, vectorized             *
     * ------------------------------------------------------------------ */
    {
        uint32_t i = 0;
        while (i < N) {
            size_t vl = __riscv_vsetvl_e64m1(N - i);

            /* --- poly 0 --- */
            vuint64m1_t v_t0 = __riscv_vle64_v_u64m1(ct0 + i, vl);
            /* center: d = t >= QHalf ? t - Q : t  (as signed int64) */
            vbool64_t gt0 = __riscv_vmsgeu_vx_u64m1_b64(v_t0, QHalf, vl);
            vuint64m1_t v_d0u = __riscv_vsub_vx_u64m1_mu(gt0, v_t0, v_t0, Q, vl);
            vint64m1_t  v_d0  = __riscv_vreinterpret_v_u64m1_i64m1(v_d0u);
            /* discard first digit */
            vint64m1_t v_r0 = __riscv_vsra_vx_i64m1(
                __riscv_vsll_vx_i64m1(v_d0, shift, vl), shift, vl);
            v_d0 = __riscv_vsra_vx_i64m1(
                __riscv_vsub_vv_i64m1(v_d0, v_r0, vl), gBits, vl);
            __riscv_vse64_v_i64m1((int64_t *)(scratch0 + i), v_d0, vl);

            /* --- poly 1 --- */
            vuint64m1_t v_t1 = __riscv_vle64_v_u64m1(ct1 + i, vl);
            vbool64_t gt1 = __riscv_vmsgeu_vx_u64m1_b64(v_t1, QHalf, vl);
            vuint64m1_t v_d1u = __riscv_vsub_vx_u64m1_mu(gt1, v_t1, v_t1, Q, vl);
            vint64m1_t  v_d1  = __riscv_vreinterpret_v_u64m1_i64m1(v_d1u);
            vint64m1_t v_r1 = __riscv_vsra_vx_i64m1(
                __riscv_vsll_vx_i64m1(v_d1, shift, vl), shift, vl);
            v_d1 = __riscv_vsra_vx_i64m1(
                __riscv_vsub_vv_i64m1(v_d1, v_r1, vl), gBits, vl);
            __riscv_vse64_v_i64m1((int64_t *)(scratch1 + i), v_d1, vl);

            i += vl;
        }
    }

    /* ------------------------------------------------------------------ *
     * Step 3: main digit loop — digitsG2/2 pairs                         *
     * ------------------------------------------------------------------ */
    for (uint32_t d = 0; d < digitsG2; d += 2) {
        uint64_t *out0 = output[d + 0];  /* ct0's digit → even slot */
        uint64_t *out1 = output[d + 1];  /* ct1's digit → odd slot  */
        uint32_t i = 0;

        while (i < N) {
            size_t vl = __riscv_vsetvl_e64m1(N - i);

            /* --- poly 0 --- */
            vint64m1_t v_d0 = __riscv_vle64_v_i64m1((const int64_t *)(scratch0 + i), vl);

            vint64m1_t v_r0 = __riscv_vsra_vx_i64m1(
                __riscv_vsll_vx_i64m1(v_d0, shift, vl), shift, vl);
            v_d0 = __riscv_vsra_vx_i64m1(
                __riscv_vsub_vv_i64m1(v_d0, v_r0, vl), gBits, vl);
            __riscv_vse64_v_i64m1((int64_t *)(scratch0 + i), v_d0, vl);

            /* if r0 < 0: r0 += Q */
            vbool64_t neg0 = __riscv_vmslt_vx_i64m1_b64(v_r0, 0, vl);
            v_r0 = __riscv_vadd_vx_i64m1_mu(neg0, v_r0, v_r0, Q_int, vl);

            /* output[d][i] += r0 */
            vint64m1_t v_o0 = __riscv_vle64_v_i64m1((const int64_t *)(out0 + i), vl);
            v_o0 = __riscv_vadd_vv_i64m1(v_o0, v_r0, vl);
            __riscv_vse64_v_i64m1((int64_t *)(out0 + i), v_o0, vl);

            /* --- poly 1 --- */
            vint64m1_t v_d1 = __riscv_vle64_v_i64m1((const int64_t *)(scratch1 + i), vl);

            vint64m1_t v_r1 = __riscv_vsra_vx_i64m1(
                __riscv_vsll_vx_i64m1(v_d1, shift, vl), shift, vl);
            v_d1 = __riscv_vsra_vx_i64m1(
                __riscv_vsub_vv_i64m1(v_d1, v_r1, vl), gBits, vl);
            __riscv_vse64_v_i64m1((int64_t *)(scratch1 + i), v_d1, vl);

            vbool64_t neg1 = __riscv_vmslt_vx_i64m1_b64(v_r1, 0, vl);
            v_r1 = __riscv_vadd_vx_i64m1_mu(neg1, v_r1, v_r1, Q_int, vl);

            vint64m1_t v_o1 = __riscv_vle64_v_i64m1((const int64_t *)(out1 + i), vl);
            v_o1 = __riscv_vadd_vv_i64m1(v_o1, v_r1, vl);
            __riscv_vse64_v_i64m1((int64_t *)(out1 + i), v_o1, vl);

            i += vl;
        }
    }
}
