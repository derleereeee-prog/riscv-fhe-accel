#include "switch_crt_basis_rvv.h"
#include <riscv_vector.h>
#include <stdlib.h>
#include <string.h>
#ifdef PROFILE_CYCLES
#include "../automorph/profile_counters.h"
extern uint64_t g_prof_switch_crt;
#endif

#ifdef FHE_ARA_STATIC_WORKSPACE
#ifndef FHE_ARA_MAX_N
#define FHE_ARA_MAX_N 512
#endif
#ifndef FHE_ARA_MAX_Q
#define FHE_ARA_MAX_Q 8
#endif
#define SWITCH_CRT_MAX_N FHE_ARA_MAX_N
#define SWITCH_CRT_MAX_Q FHE_ARA_MAX_Q
static uint64_t switch_crt_static_x[SWITCH_CRT_MAX_Q * SWITCH_CRT_MAX_N]
    __attribute__((aligned(64)));
static uint64_t *switch_crt_static_ptrs[SWITCH_CRT_MAX_Q];
#endif

/* ── shared helpers ─────────────────────────────────────────────────────────*/

/*
 * Vector Barrett ModMulFastConst:
 *   result[ri] = (src[ri] * inv) mod qi
 *   precon = floor(inv * 2^64 / qi)
 */
static void mod_mul_fast_const_rvv(
        const uint64_t *src,
        uint64_t inv, uint64_t precon, uint64_t qi,
        uint64_t *dst,
        uint32_t N)
{
    for (uint32_t off = 0; off < N; ) {
        size_t vl = __riscv_vsetvl_e64m1(N - off);
        vuint64m1_t vs  = __riscv_vle64_v_u64m1(src + off, vl);
        vuint64m1_t vq  = __riscv_vmulhu_vx_u64m1(vs, precon, vl);
        vuint64m1_t vp  = __riscv_vmul_vx_u64m1(vs, inv, vl);
        vuint64m1_t vsq = __riscv_vmul_vx_u64m1(vq, qi, vl);
        vuint64m1_t res = __riscv_vsub_vv_u64m1(vp, vsq, vl);
        vbool64_t mask  = __riscv_vmsgeu_vx_u64m1_b64(res, qi, vl);
        res = __riscv_vsub_vx_u64m1_mu(mask, res, res, qi, vl);
        __riscv_vse64_v_u64m1(dst + off, res, vl);
        off += (uint32_t)vl;
    }
}

/*
 * Vector 128-bit Barrett reduction:
 *   result[ri] = (acc_hi[ri] * 2^64 + acc_lo[ri]) mod modulus
 *
 * Faithfully vectorizes BarrettUint128ModUint64 from utilities-int.h.
 * mu = (mu_hi << 64) | mu_lo = floor(2^128 / modulus)
 */
static void barrett128_reduce_rvv(
        vuint64m1_t acc_lo, vuint64m1_t acc_hi,
        uint64_t mu_lo_s, uint64_t mu_hi_s, uint64_t modulus,
        uint64_t *dst, size_t vl)
{
    vuint64m1_t left_hi = __riscv_vmulhu_vx_u64m1(acc_lo, mu_lo_s, vl);

    vuint64m1_t mid1_lo = __riscv_vmul_vx_u64m1(acc_lo, mu_hi_s, vl);
    vuint64m1_t mid1_hi = __riscv_vmulhu_vx_u64m1(acc_lo, mu_hi_s, vl);

    vuint64m1_t tmp1    = __riscv_vadd_vv_u64m1(mid1_lo, left_hi, vl);
    vbool64_t   carry   = __riscv_vmsltu_vv_u64m1_b64(tmp1, mid1_lo, vl);
    vuint64m1_t one_v   = __riscv_vmv_v_x_u64m1(1, vl);
    vuint64m1_t zero_v  = __riscv_vmv_v_x_u64m1(0, vl);
    vuint64m1_t carry_v = __riscv_vmerge_vvm_u64m1(zero_v, one_v, carry, vl);
    vuint64m1_t tmp2    = __riscv_vadd_vv_u64m1(mid1_hi, carry_v, vl);

    vuint64m1_t mid2_lo = __riscv_vmul_vx_u64m1(acc_hi, mu_lo_s, vl);
    vuint64m1_t mid2_hi = __riscv_vmulhu_vx_u64m1(acc_hi, mu_lo_s, vl);

    vuint64m1_t tmp1b   = __riscv_vadd_vv_u64m1(tmp1, mid2_lo, vl);
    carry               = __riscv_vmsltu_vv_u64m1_b64(tmp1b, tmp1, vl);
    carry_v             = __riscv_vmerge_vvm_u64m1(zero_v, one_v, carry, vl);
    vuint64m1_t left_hi2= __riscv_vadd_vv_u64m1(mid2_hi, carry_v, vl);

    vuint64m1_t q = __riscv_vmul_vx_u64m1(acc_hi, mu_hi_s, vl);
    q = __riscv_vadd_vv_u64m1(q, tmp2, vl);
    q = __riscv_vadd_vv_u64m1(q, left_hi2, vl);

    vuint64m1_t qm  = __riscv_vmul_vx_u64m1(q, modulus, vl);
    vuint64m1_t res = __riscv_vsub_vv_u64m1(acc_lo, qm, vl);

    vbool64_t mask = __riscv_vmsgeu_vx_u64m1_b64(res, modulus, vl);
    res = __riscv_vsub_vx_u64m1_mu(mask, res, res, modulus, vl);
    mask = __riscv_vmsgeu_vx_u64m1_b64(res, modulus, vl);
    res = __riscv_vsub_vx_u64m1_mu(mask, res, res, modulus, vl);

    __riscv_vse64_v_u64m1(dst, res, vl);
}

/* ── V1: original vmulhu + per-step carry ────────────────────────────────────
 *
 * Pass 2 inner loop:
 *   acc128 += x[i][ri] × hat_modp[i][j]  using vmul+vmulhu for 128-bit product
 *   carry from acc_lo into acc_hi tracked per iteration via vmsltu+vmerge
 *
 * Pros: fewer instructions per step (8), simple structure
 * Cons: vmsltu+vmerge dependency chain in every sizeQ iteration
 */
static void approx_switch_crt_basis_rvv_v1(
    const uint64_t * const * src,
    const uint64_t *         inv,
    const uint64_t *         precon,
    const uint64_t *         qi,
    const uint64_t * const * hat_modp,
    const uint64_t *         mu_lo,
    const uint64_t *         mu_hi,
    const uint64_t *         pj,
    uint64_t       * const * dst,
    uint32_t N, uint32_t sizeQ, uint32_t sizeP)
{
    uint64_t *x_buf = (uint64_t *)malloc((size_t)sizeQ * N * sizeof(uint64_t));
    uint64_t **x    = (uint64_t **)malloc(sizeQ * sizeof(uint64_t *));
    for (uint32_t i = 0; i < sizeQ; i++) {
        x[i] = x_buf + (size_t)i * N;
        mod_mul_fast_const_rvv(src[i], inv[i], precon[i], qi[i], x[i], N);
    }

    for (uint32_t j = 0; j < sizeP; j++) {
        const uint64_t mu_lo_j = mu_lo[j];
        const uint64_t mu_hi_j = mu_hi[j];
        const uint64_t pj_j    = pj[j];

        uint32_t off = 0;
        while (off < N) {
            size_t vl = __riscv_vsetvl_e64m1(N - off);

            /* Hoist constant vectors outside sizeQ loop */
            vuint64m1_t one_v  = __riscv_vmv_v_x_u64m1(1, vl);
            vuint64m1_t zero_v = __riscv_vmv_v_x_u64m1(0, vl);

            vuint64m1_t acc_lo = zero_v;
            vuint64m1_t acc_hi = zero_v;

            for (uint32_t i = 0; i < sizeQ; i++) {
                uint64_t c = hat_modp[i][j];
                vuint64m1_t vx = __riscv_vle64_v_u64m1(x[i] + off, vl);

                vuint64m1_t prod_lo = __riscv_vmul_vx_u64m1(vx, c, vl);
                vuint64m1_t prod_hi = __riscv_vmulhu_vx_u64m1(vx, c, vl);

                vuint64m1_t old_lo  = acc_lo;
                acc_lo = __riscv_vadd_vv_u64m1(acc_lo, prod_lo, vl);
                vbool64_t carry     = __riscv_vmsltu_vv_u64m1_b64(acc_lo, old_lo, vl);
                vuint64m1_t carry_v = __riscv_vmerge_vvm_u64m1(zero_v, one_v, carry, vl);

                acc_hi = __riscv_vadd_vv_u64m1(acc_hi, prod_hi, vl);
                acc_hi = __riscv_vadd_vv_u64m1(acc_hi, carry_v, vl);
            }

            barrett128_reduce_rvv(acc_lo, acc_hi,
                                  mu_lo_j, mu_hi_j, pj_j,
                                  dst[j] + off, vl);
            off += (uint32_t)vl;
        }
    }

    free(x);
    free(x_buf);
}

/* ── V2: 32-bit split, deferred carry ───────────────────────────────────────
 *
 * Each 64-bit product x[i][ri] × c is split into four 32-bit sub-products:
 *   x = x_hi*2^32 + x_lo,  c = c_hi*2^32 + c_lo
 *   x×c = x_hi*c_hi*2^64 + (x_lo*c_hi + x_hi*c_lo)*2^32 + x_lo*c_lo
 *
 * Four accumulators (all uint64, no vmulhu needed):
 *   acc_ll  ← Σ x_lo * c_lo   (can overflow; carry tracked)
 *   acc_lh  ← Σ x_lo * c_hi   (no overflow for P≤62 and sizeQ < 2^(64-P))
 *   acc_hl  ← Σ x_hi * c_lo   (same)
 *   acc_hh  ← Σ x_hi * c_hi   (same)
 *
 * After the sizeQ loop, combine once into (final_lo, final_hi) → Barrett128.
 *
 * Pros: no vmulhu in the inner loop; carry tracking deferred (one vmsltu
 *       per sizeQ step only for acc_ll); suitable for hardware with fast
 *       32-bit multiplier throughput
 * Cons: more instructions per step (~12 vs 8); carry for acc_ll still needed
 *
 * Correctness range: acc_lh/acc_hl/acc_hh don't overflow when
 *   sizeQ * (2^P)^2 / 2^64 < 1  where P = max prime bit-width.
 *   For P=62: sizeQ < 4; for P=50: sizeQ < 16384. Safe for typical CKKS.
 */
static void approx_switch_crt_basis_rvv_v2(
    const uint64_t * const * src,
    const uint64_t *         inv,
    const uint64_t *         precon,
    const uint64_t *         qi,
    const uint64_t * const * hat_modp,
    const uint64_t *         mu_lo,
    const uint64_t *         mu_hi,
    const uint64_t *         pj,
    uint64_t       * const * dst,
    uint32_t N, uint32_t sizeQ, uint32_t sizeP)
{
#ifdef PROFILE_CYCLES
    uint64_t normalize_t0 = _prof_rdcycle();
#endif
    uint64_t *x_buf;
    uint64_t **x;
#ifdef FHE_ARA_STATIC_WORKSPACE
    if (N > SWITCH_CRT_MAX_N || sizeQ > SWITCH_CRT_MAX_Q)
        return;
    x_buf = switch_crt_static_x;
    x = switch_crt_static_ptrs;
#else
    x_buf = (uint64_t *)malloc((size_t)sizeQ * N * sizeof(uint64_t));
    x    = (uint64_t **)malloc(sizeQ * sizeof(uint64_t *));
#endif
    for (uint32_t i = 0; i < sizeQ; i++) {
        x[i] = x_buf + (size_t)i * N;
        mod_mul_fast_const_rvv(src[i], inv[i], precon[i], qi[i], x[i], N);
    }

#ifdef PROFILE_CYCLES
    const uint64_t normalize_elapsed = _prof_rdcycle() - normalize_t0;
    prof_record_leaf(PROF_LEAF_SWITCH_CRT_NORMALIZE, normalize_elapsed,
                     (uint64_t)N * sizeQ);
    uint64_t mac_reduce_t0 = _prof_rdcycle();
#endif

    for (uint32_t j = 0; j < sizeP; j++) {
        const uint64_t mu_lo_j = mu_lo[j];
        const uint64_t mu_hi_j = mu_hi[j];
        const uint64_t pj_j    = pj[j];

        uint32_t off = 0;
        while (off < N) {
            size_t vl = __riscv_vsetvl_e64m1(N - off);

            vuint64m1_t one_v  = __riscv_vmv_v_x_u64m1(1, vl);
            vuint64m1_t zero_v = __riscv_vmv_v_x_u64m1(0, vl);

            vuint64m1_t acc_ll    = zero_v;
            vuint64m1_t acc_ll_ov = zero_v; /* carry count for acc_ll wraps */
            vuint64m1_t acc_lh    = zero_v;
            vuint64m1_t acc_hl    = zero_v;
            vuint64m1_t acc_hh    = zero_v;

            for (uint32_t i = 0; i < sizeQ; i++) {
                uint64_t c    = hat_modp[i][j];
                uint64_t c_lo = (uint32_t)c;       /* lower 32 bits */
                uint64_t c_hi = c >> 32;            /* upper 32 bits */

                vuint64m1_t vx    = __riscv_vle64_v_u64m1(x[i] + off, vl);
                vuint64m1_t vx_lo = __riscv_vand_vx_u64m1(vx, 0xFFFFFFFFULL, vl);
                vuint64m1_t vx_hi = __riscv_vsrl_vx_u64m1(vx, 32, vl);

                /* Sub-products: both operands ≤ 2^32, product fits in uint64 */
                vuint64m1_t p_ll = __riscv_vmul_vx_u64m1(vx_lo, c_lo, vl);
                vuint64m1_t p_lh = __riscv_vmul_vx_u64m1(vx_lo, c_hi, vl);
                vuint64m1_t p_hl = __riscv_vmul_vx_u64m1(vx_hi, c_lo, vl);
                vuint64m1_t p_hh = __riscv_vmul_vx_u64m1(vx_hi, c_hi, vl);

                /* acc_ll: track overflow into acc_ll_ov */
                vuint64m1_t prev_ll = acc_ll;
                acc_ll = __riscv_vadd_vv_u64m1(acc_ll, p_ll, vl);
                vbool64_t carry     = __riscv_vmsltu_vv_u64m1_b64(acc_ll, prev_ll, vl);
                vuint64m1_t carry_v = __riscv_vmerge_vvm_u64m1(zero_v, one_v, carry, vl);
                acc_ll_ov = __riscv_vadd_vv_u64m1(acc_ll_ov, carry_v, vl);

                /* acc_lh, acc_hl, acc_hh: no carry tracking needed */
                acc_lh = __riscv_vadd_vv_u64m1(acc_lh, p_lh, vl);
                acc_hl = __riscv_vadd_vv_u64m1(acc_hl, p_hl, vl);
                acc_hh = __riscv_vadd_vv_u64m1(acc_hh, p_hh, vl);
            }

            /* Combine into (final_lo, final_hi):
             *   mid       = acc_lh + acc_hl               (bits 32..95 contribution)
             *   final_lo  = acc_ll + (mid << 32)          (may carry)
             *   final_hi  = acc_ll_ov + acc_hh + (mid >> 32) + carry_from_final_lo
             */
            vuint64m1_t mid     = __riscv_vadd_vv_u64m1(acc_lh, acc_hl, vl);
            vuint64m1_t mid_lo  = __riscv_vsll_vx_u64m1(mid, 32, vl);
            vuint64m1_t mid_hi  = __riscv_vsrl_vx_u64m1(mid, 32, vl);

            vuint64m1_t final_lo = __riscv_vadd_vv_u64m1(acc_ll, mid_lo, vl);
            vbool64_t   lo_carry = __riscv_vmsltu_vv_u64m1_b64(final_lo, acc_ll, vl);
            vuint64m1_t lo_cv    = __riscv_vmerge_vvm_u64m1(zero_v, one_v, lo_carry, vl);

            vuint64m1_t final_hi = __riscv_vadd_vv_u64m1(acc_ll_ov, acc_hh, vl);
            final_hi = __riscv_vadd_vv_u64m1(final_hi, mid_hi, vl);
            final_hi = __riscv_vadd_vv_u64m1(final_hi, lo_cv, vl);

            barrett128_reduce_rvv(final_lo, final_hi,
                                  mu_lo_j, mu_hi_j, pj_j,
                                  dst[j] + off, vl);
            off += (uint32_t)vl;
        }
    }

#ifdef PROFILE_CYCLES
    const uint64_t mac_reduce_elapsed = _prof_rdcycle() - mac_reduce_t0;
    prof_record_leaf(PROF_LEAF_SWITCH_CRT_MAC_REDUCE, mac_reduce_elapsed,
                     (uint64_t)N * sizeQ * sizeP);
#endif

#ifndef FHE_ARA_STATIC_WORKSPACE
    free(x);
    free(x_buf);
#endif
}

/* ── public entry point — currently routes to V2 ────────────────────────────*/
void approx_switch_crt_basis_rvv(
    const uint64_t * const * src,
    const uint64_t *         inv,
    const uint64_t *         precon,
    const uint64_t *         qi,
    const uint64_t * const * hat_modp,
    const uint64_t *         mu_lo,
    const uint64_t *         mu_hi,
    const uint64_t *         pj,
    uint64_t       * const * dst,
    uint32_t N, uint32_t sizeQ, uint32_t sizeP)
{
#ifdef PROFILE_CYCLES
    uint64_t _t0 = _prof_rdcycle();
#endif
    approx_switch_crt_basis_rvv_v2(
        src, inv, precon, qi, hat_modp,
        mu_lo, mu_hi, pj, dst,
        N, sizeQ, sizeP);
#ifdef PROFILE_CYCLES
    const uint64_t elapsed = _prof_rdcycle() - _t0;
    g_prof_switch_crt += elapsed;
#endif
}
