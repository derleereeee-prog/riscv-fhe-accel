// Public-RNS F2: direct frequency-domain multiply-accumulate.
#include "public_cham_mac_rvv.h"
#include "public_cham_ara_profile.h"
#include <riscv_vector.h>
#ifdef PUBLIC_CHAM_KERNEL_M1
#include "../../../external_repos/ara/apps/fhe_modular_mac_full_branchless_m1/kernel/poly_mac_rvv.h"
static uint64_t m1_calls;
uint64_t public_cham_m1_calls(void) { return m1_calls; }
#endif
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
#ifdef PUBLIC_CHAM_MAC_M1_CORRECTION
    // CHAM's 35/39-bit moduli keep the Barrett remainder below 2^63.
    // Unsigned underflow makes result-q larger when result is already reduced.
    result = __riscv_vminu_vv_u64m1(result, __riscv_vsub_vv_u64m1(result, modulus, vl), vl);
    return __riscv_vminu_vv_u64m1(result, __riscv_vsub_vv_u64m1(result, modulus, vl), vl);
#else
    vbool64_t atLeastModulus = __riscv_vmsgeu_vv_u64m1_b64(result, modulus, vl);
    result = __riscv_vsub_vv_u64m1_mu(atLeastModulus, result, result, modulus, vl);
    atLeastModulus = __riscv_vmsgeu_vv_u64m1_b64(result, modulus, vl);
    return __riscv_vsub_vv_u64m1_mu(atLeastModulus, result, result, modulus, vl);
#endif
}

void public_cham_mac_rvv(uint64_t *destination, const uint64_t *lhs, const uint64_t *rhs,
                         size_t count, uint64_t modulus) {
    uint64_t mu;
    int n_shift, n7, n64, n764;
    CHAM_PROFILE_MARK(30);
    parameters(modulus, &mu, &n_shift, &n7, &n64, &n764);
    CHAM_PROFILE_MARK(31);
#ifdef PUBLIC_CHAM_KERNEL_M1
    CHAM_PROFILE_MARK(32);
    poly_mac_rvv(destination, lhs, rhs, count, modulus, mu, n_shift, n7, n64, n764);
    CHAM_PROFILE_MARK(33);
    ++m1_calls;
    return;
#endif
    for (size_t i = 0; i < count;) {
        size_t vl = __riscv_vsetvl_e64m1(count - i);
        vuint64m1_t q = __riscv_vmv_v_x_u64m1(modulus, vl);
        vuint64m1_t m = __riscv_vmv_v_x_u64m1(mu, vl);
        vuint64m1_t a = __riscv_vle64_v_u64m1(lhs + i, vl);
        vuint64m1_t b = __riscv_vle64_v_u64m1(rhs + i, vl);
        vuint64m1_t old = __riscv_vle64_v_u64m1(destination + i, vl);
        vuint64m1_t product = barrett_multiply_vl(a, b, m, q, n_shift, n7, n64, n764, vl);
        vuint64m1_t sum = __riscv_vadd_vv_u64m1(old, product, vl);
#ifdef PUBLIC_CHAM_MAC_M1_CORRECTION
        sum = __riscv_vminu_vv_u64m1(sum, __riscv_vsub_vv_u64m1(sum, q, vl), vl);
#else
        vbool64_t ge = __riscv_vmsgeu_vv_u64m1_b64(sum, q, vl);
        sum = __riscv_vsub_vv_u64m1_mu(ge, sum, sum, q, vl);
#endif
        __riscv_vse64_v_u64m1(destination + i, sum, vl);
        i += vl;
    }
}

#ifdef CHAM_H4_M1_BOUNDARY
#include "../../../external_repos/ara/apps/fhe_cham_packing/ntt_m1_boundary.h"
void public_cham_mac_prepare_pair(cham_ntt_m1_context *ctx, uint64_t q) {
    ctx->q=q;
#ifndef CHAM_KEY_SHOUP
    parameters(q,&ctx->mu,&ctx->n_shift,&ctx->n7,&ctx->n64,&ctx->n764);
#endif
    m1_calls+=2;
}
#endif
