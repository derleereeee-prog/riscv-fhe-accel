// Public CHAM RVV butterfly and independently selectable F3/F4 endpoints.
#include "public_cham_ntt_f1.h"
#include "raw_ntt_rvv.h"
#include <riscv_vector.h>
static uint64_t barrett_mu(uint64_t q, int *n_shift, int *n7, int *n64, int *n764) {
    const int msb = 64 - __builtin_clzll(q);
    *n_shift = msb - 2;
    *n7 = *n_shift + 7;
    *n64 = 64 - *n_shift;
    *n764 = 64 - *n7;
    return (uint64_t)((((__uint128_t)1) << (2 * msb + 3)) / q);
}

static void parameters(uint64_t q, uint64_t *mu, int *n_shift, int *n7, int *n64, int *n764) {
    *mu = barrett_mu(q, n_shift, n7, n64, n764);
}

static vuint64m1_t barrett_multiply_vl(vuint64m1_t lhs, vuint64m1_t rhs, vuint64m1_t mu,
                                       vuint64m1_t modulus, int n_shift, int n7, int n64, int n764,
                                       size_t vl) {
    const vuint64m1_t highProduct = __riscv_vmulhu_vv_u64m1(lhs, rhs, vl);
    const vuint64m1_t lowProduct = __riscv_vmul_vv_u64m1(lhs, rhs, vl);
    const vuint64m1_t x1 = __riscv_vor_vv_u64m1(__riscv_vsrl_vx_u64m1(lowProduct, n_shift, vl),
                                                __riscv_vsll_vx_u64m1(highProduct, n64, vl), vl);
    const vuint64m1_t highMuProduct = __riscv_vmulhu_vv_u64m1(x1, mu, vl);
    const vuint64m1_t lowMuProduct = __riscv_vmul_vv_u64m1(x1, mu, vl);
    const vuint64m1_t quotientEstimate =
        __riscv_vor_vv_u64m1(__riscv_vsrl_vx_u64m1(lowMuProduct, n7, vl),
                             __riscv_vsll_vx_u64m1(highMuProduct, n764, vl), vl);
    const vuint64m1_t roundedQuotient = __riscv_vmul_vv_u64m1(quotientEstimate, modulus, vl);
    vuint64m1_t result = __riscv_vsub_vv_u64m1(lowProduct, roundedQuotient, vl);
    vbool64_t atLeastModulus = __riscv_vmsgeu_vv_u64m1_b64(result, modulus, vl);
    result = __riscv_vsub_vv_u64m1_mu(atLeastModulus, result, result, modulus, vl);
    atLeastModulus = __riscv_vmsgeu_vv_u64m1_b64(result, modulus, vl);
    return __riscv_vsub_vv_u64m1_mu(atLeastModulus, result, result, modulus, vl);
}

void public_cham_ntt_stage_fused_rvv(uint64_t *values, const uint64_t *twiddles, size_t count,
                                     size_t half_length, uint64_t modulus) {
    const size_t length = half_length << 1;
    uint64_t mu;
    int n_shift;
    int n7;
    int n64;
    int n764;
    parameters(modulus, &mu, &n_shift, &n7, &n64, &n764);
    for (size_t block = 0; block < count; block += length) {
        for (size_t lane = 0; lane < half_length;) {
            const size_t vl = __riscv_vsetvl_e64m1(half_length - lane);
            const vuint64m1_t even = __riscv_vle64_v_u64m1(values + block + lane, vl);
            const vuint64m1_t oddInput =
                __riscv_vle64_v_u64m1(values + block + half_length + lane, vl);
            const vuint64m1_t twiddle = __riscv_vle64_v_u64m1(twiddles + lane, vl);
            const vuint64m1_t q = __riscv_vmv_v_x_u64m1(modulus, vl);
            const vuint64m1_t barrettMu = __riscv_vmv_v_x_u64m1(mu, vl);
            const vuint64m1_t odd =
                barrett_multiply_vl(oddInput, twiddle, barrettMu, q, n_shift, n7, n64, n764, vl);

            vuint64m1_t sum = __riscv_vadd_vv_u64m1(even, odd, vl);
            vbool64_t ge_q = __riscv_vmsgeu_vv_u64m1_b64(sum, q, vl);
            sum = __riscv_vsub_vv_u64m1_mu(ge_q, sum, sum, q, vl);

            vuint64m1_t difference = __riscv_vadd_vv_u64m1(even, q, vl);
            difference = __riscv_vsub_vv_u64m1(difference, odd, vl);
            ge_q = __riscv_vmsgeu_vv_u64m1_b64(difference, q, vl);
            difference = __riscv_vsub_vv_u64m1_mu(ge_q, difference, difference, q, vl);

            __riscv_vse64_v_u64m1(values + block + lane, sum, vl);
            __riscv_vse64_v_u64m1(values + block + half_length + lane, difference, vl);
            lane += vl;
        }
    }
}

void public_cham_ntt_stage_materialized_rvv(uint64_t *values, const uint64_t *twiddles,
                                            uint64_t *product_scratch, size_t count,
                                            size_t half_length, uint64_t modulus) {
    const size_t length = half_length << 1;
    for (size_t block = 0; block < count; block += length) {
        coefficient_hmvp_raw_ntt_mul_vectors_rvv(values + block + half_length, twiddles,
                                                 product_scratch, half_length, modulus);
        for (size_t lane = 0; lane < half_length;) {
            const size_t vl = __riscv_vsetvl_e64m1(half_length - lane);
            const vuint64m1_t even = __riscv_vle64_v_u64m1(values + block + lane, vl);
            const vuint64m1_t odd = __riscv_vle64_v_u64m1(product_scratch + lane, vl);
            const vuint64m1_t q = __riscv_vmv_v_x_u64m1(modulus, vl);

            vuint64m1_t sum = __riscv_vadd_vv_u64m1(even, odd, vl);
            vbool64_t ge_q = __riscv_vmsgeu_vv_u64m1_b64(sum, q, vl);
            sum = __riscv_vsub_vv_u64m1_mu(ge_q, sum, sum, q, vl);

            vuint64m1_t difference = __riscv_vadd_vv_u64m1(even, q, vl);
            difference = __riscv_vsub_vv_u64m1(difference, odd, vl);
            ge_q = __riscv_vmsgeu_vv_u64m1_b64(difference, q, vl);
            difference = __riscv_vsub_vv_u64m1_mu(ge_q, difference, difference, q, vl);

            __riscv_vse64_v_u64m1(values + block + lane, sum, vl);
            __riscv_vse64_v_u64m1(values + block + half_length + lane, difference, vl);
            lane += vl;
        }
    }
}

// offsets are setup-time bit-reversed byte indices. Input/output must be disjoint.
void public_cham_ntt_first_rvv(const uint64_t *input, uint64_t *output,
                              const uint64_t *offsets, const uint64_t *twist,
                              size_t count, uint64_t modulus) {
    uint64_t mu; int ns, n7, n64, n764;
    parameters(modulus, &mu, &ns, &n7, &n64, &n764);
    for (size_t pair = 0; pair < count / 2;) {
        size_t vl = __riscv_vsetvl_e64m1(count / 2 - pair);
        vuint64m1_t ia = __riscv_vlse64_v_u64m1(offsets + 2 * pair, 16, vl);
        vuint64m1_t ib = __riscv_vlse64_v_u64m1(offsets + 2 * pair + 1, 16, vl);
        vuint64m1_t a = __riscv_vluxei64_v_u64m1(input, ia, vl);
        vuint64m1_t b = __riscv_vluxei64_v_u64m1(input, ib, vl);
        vuint64m1_t q = __riscv_vmv_v_x_u64m1(modulus, vl);
        vuint64m1_t vm = __riscv_vmv_v_x_u64m1(mu, vl);
        if (twist) {
            a = barrett_multiply_vl(a, __riscv_vluxei64_v_u64m1(twist, ia, vl), vm, q, ns, n7, n64, n764, vl);
            b = barrett_multiply_vl(b, __riscv_vluxei64_v_u64m1(twist, ib, vl), vm, q, ns, n7, n64, n764, vl);
        }
        vuint64m1_t sum = __riscv_vadd_vv_u64m1(a, b, vl);
        sum = __riscv_vsub_vv_u64m1_mu(__riscv_vmsgeu_vv_u64m1_b64(sum, q, vl), sum, sum, q, vl);
        vuint64m1_t diff = __riscv_vsub_vv_u64m1(__riscv_vadd_vv_u64m1(a, q, vl), b, vl);
        diff = __riscv_vsub_vv_u64m1_mu(__riscv_vmsgeu_vv_u64m1_b64(diff, q, vl), diff, diff, q, vl);
        __riscv_vsse64_v_u64m1(output + 2 * pair, 16, sum, vl);
        __riscv_vsse64_v_u64m1(output + 2 * pair + 1, 16, diff, vl);
        pair += vl;
    }
}

void public_cham_ntt_last_scaled_rvv(uint64_t *values, const uint64_t *twiddles, const uint64_t *scales, size_t count, uint64_t modulus) {
    const size_t half_length = count / 2;
    const size_t length = count;
    uint64_t mu;
    int n_shift;
    int n7;
    int n64;
    int n764;
    parameters(modulus, &mu, &n_shift, &n7, &n64, &n764);
    for (size_t block = 0; block < count; block += length) {
        for (size_t lane = 0; lane < half_length;) {
            const size_t vl = __riscv_vsetvl_e64m1(half_length - lane);
            const vuint64m1_t even = __riscv_vle64_v_u64m1(values + block + lane, vl);
            const vuint64m1_t oddInput =
                __riscv_vle64_v_u64m1(values + block + half_length + lane, vl);
            const vuint64m1_t twiddle = __riscv_vle64_v_u64m1(twiddles + lane, vl);
            const vuint64m1_t q = __riscv_vmv_v_x_u64m1(modulus, vl);
            const vuint64m1_t barrettMu = __riscv_vmv_v_x_u64m1(mu, vl);
            const vuint64m1_t odd =
                barrett_multiply_vl(oddInput, twiddle, barrettMu, q, n_shift, n7, n64, n764, vl);

            vuint64m1_t sum = __riscv_vadd_vv_u64m1(even, odd, vl);
            vbool64_t ge_q = __riscv_vmsgeu_vv_u64m1_b64(sum, q, vl);
            sum = __riscv_vsub_vv_u64m1_mu(ge_q, sum, sum, q, vl);

            vuint64m1_t difference = __riscv_vadd_vv_u64m1(even, q, vl);
            difference = __riscv_vsub_vv_u64m1(difference, odd, vl);
            ge_q = __riscv_vmsgeu_vv_u64m1_b64(difference, q, vl);
            difference = __riscv_vsub_vv_u64m1_mu(ge_q, difference, difference, q, vl);

            sum = barrett_multiply_vl(sum, __riscv_vle64_v_u64m1(scales + block + lane, vl), barrettMu, q, n_shift, n7, n64, n764, vl);
            difference = barrett_multiply_vl(difference, __riscv_vle64_v_u64m1(scales + block + half_length + lane, vl), barrettMu, q, n_shift, n7, n64, n764, vl);
            __riscv_vse64_v_u64m1(values + block + lane, sum, vl);
            __riscv_vse64_v_u64m1(values + block + half_length + lane, difference, vl);
            lane += vl;
        }
    }
}
