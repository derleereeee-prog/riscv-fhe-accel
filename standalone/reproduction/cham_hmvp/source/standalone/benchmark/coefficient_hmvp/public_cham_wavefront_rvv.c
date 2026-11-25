// Single-stream CHAM L4 NTT(term1) last-stage / MAC(term0) wavefront.
#include "public_cham_wavefront_rvv.h"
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


static vuint64m1_t add_mod(vuint64m1_t a, vuint64m1_t b, vuint64m1_t q, size_t vl) {
    vuint64m1_t x = __riscv_vadd_vv_u64m1(a, b, vl);
    return __riscv_vsub_vv_u64m1_mu(__riscv_vmsgeu_vv_u64m1_b64(x, q, vl), x, x, q, vl);
}
static vuint64m1_t finish_product(vuint64m1_t high, vuint64m1_t low,
                                vuint64m1_t mu, vuint64m1_t q,
                                int ns, int n7, int n64, int n764, size_t vl) {
    vuint64m1_t x = __riscv_vor_vv_u64m1(__riscv_vsrl_vx_u64m1(low, ns, vl), __riscv_vsll_vx_u64m1(high, n64, vl), vl);
    vuint64m1_t h = __riscv_vmulhu_vv_u64m1(x, mu, vl);
    vuint64m1_t l = __riscv_vmul_vv_u64m1(x, mu, vl);
    vuint64m1_t quotient = __riscv_vor_vv_u64m1(__riscv_vsrl_vx_u64m1(l, n7, vl), __riscv_vsll_vx_u64m1(h, n764, vl), vl);
    vuint64m1_t result = __riscv_vsub_vv_u64m1(low, __riscv_vmul_vv_u64m1(quotient, q, vl), vl);
    result = __riscv_vsub_vv_u64m1_mu(__riscv_vmsgeu_vv_u64m1_b64(result, q, vl), result, result, q, vl);
    return __riscv_vsub_vv_u64m1_mu(__riscv_vmsgeu_vv_u64m1_b64(result, q, vl), result, result, q, vl);
}
static void mac_tile(uint64_t *out, const uint64_t *input, const uint64_t *key,
                     vuint64m1_t mu, vuint64m1_t q, int ns, int n7, int n64, int n764, size_t vl) {
    vuint64m1_t product = barrett_multiply_vl(__riscv_vle64_v_u64m1(input, vl), __riscv_vle64_v_u64m1(key, vl), mu, q, ns, n7, n64, n764, vl);
    __riscv_vse64_v_u64m1(out, add_mod(__riscv_vle64_v_u64m1(out, vl), product, q, vl), vl);
}
static void resident_mac(uint64_t *out, vuint64m1_t input, const uint64_t *key,
                         vuint64m1_t mu, vuint64m1_t q, int ns, int n7, int n64, int n764, size_t vl) {
    vuint64m1_t product = barrett_multiply_vl(input, __riscv_vle64_v_u64m1(key, vl), mu, q, ns, n7, n64, n764, vl);
    __riscv_vse64_v_u64m1(out, add_mod(__riscv_vle64_v_u64m1(out, vl), product, q, vl), vl);
}
// mode=1 serial, mode=2 scheduled/materialized, mode=3 scheduled/resident. All pointer ranges disjoint.
__attribute__((noinline))
void public_cham_wavefront_last_mac_rvv(uint64_t *d1, const uint64_t *d0,
                                       const uint64_t *k00, const uint64_t *k01,
                                       const uint64_t *k10, const uint64_t *k11,
                                       uint64_t *s0, uint64_t *s1, const uint64_t *twiddles,
                                       size_t count, uint64_t modulus, unsigned mode) {
    int ns, n7, n64, n764; uint64_t mu;
    parameters(modulus, &mu, &ns, &n7, &n64, &n764);
    const size_t half = count / 2;
    if (mode == 1) {
        for (size_t i = 0; i < count;) {
            size_t vl = __riscv_vsetvl_e64m1(count - i);
            vuint64m1_t q = __riscv_vmv_v_x_u64m1(modulus, vl);
            vuint64m1_t m = __riscv_vmv_v_x_u64m1(mu, vl);
            mac_tile(s0 + i, d0 + i, k00 + i, m, q, ns, n7, n64, n764, vl);
            mac_tile(s1 + i, d0 + i, k01 + i, m, q, ns, n7, n64, n764, vl);
            i += vl;
        }
        for (size_t i = 0; i < half;) {
            size_t vl = __riscv_vsetvl_e64m1(half - i);
            vuint64m1_t q = __riscv_vmv_v_x_u64m1(modulus, vl);
            vuint64m1_t m = __riscv_vmv_v_x_u64m1(mu, vl);
            vuint64m1_t even = __riscv_vle64_v_u64m1(d1 + i, vl);
            vuint64m1_t odd = barrett_multiply_vl(__riscv_vle64_v_u64m1(d1 + half + i, vl),
                __riscv_vle64_v_u64m1(twiddles + i, vl), m, q, ns, n7, n64, n764, vl);
            vuint64m1_t upper = add_mod(even, odd, q, vl);
            vuint64m1_t lower = __riscv_vsub_vv_u64m1(__riscv_vadd_vv_u64m1(even, q, vl), odd, vl);
            lower = __riscv_vsub_vv_u64m1_mu(__riscv_vmsgeu_vv_u64m1_b64(lower, q, vl), lower, lower, q, vl);
            __riscv_vse64_v_u64m1(d1 + i, upper, vl);
            __riscv_vse64_v_u64m1(d1 + half + i, lower, vl);
            i += vl;
        }
        return;
    }
    for (size_t i = 0; i < half;) {
        size_t vl = __riscv_vsetvl_e64m1(half - i);
        vuint64m1_t q = __riscv_vmv_v_x_u64m1(modulus, vl), m = __riscv_vmv_v_x_u64m1(mu, vl);
        vuint64m1_t even = __riscv_vle64_v_u64m1(d1 + i, vl);
        vuint64m1_t odd = __riscv_vle64_v_u64m1(d1 + half + i, vl);
        vuint64m1_t w = __riscv_vle64_v_u64m1(twiddles + i, vl);
        vuint64m1_t a = __riscv_vle64_v_u64m1(d0 + i, vl);
        vuint64m1_t b = __riscv_vle64_v_u64m1(k00 + i, vl);
        vuint64m1_t nh, mh, nl, ml;
        // Four independent products, named PCs for committed issue-side attribution.
        __asm__ volatile(
            ".global public_cham_wf_ntt_mulhi_pc\npublic_cham_wf_ntt_mulhi_pc:\nvmulhu.vv %0, %4, %5\n"
            ".global public_cham_wf_mac_mulhi_pc\npublic_cham_wf_mac_mulhi_pc:\nvmulhu.vv %1, %6, %7\n"
            ".global public_cham_wf_ntt_mullo_pc\npublic_cham_wf_ntt_mullo_pc:\nvmul.vv %2, %4, %5\n"
            ".global public_cham_wf_mac_mullo_pc\npublic_cham_wf_mac_mullo_pc:\nvmul.vv %3, %6, %7\n"
            : "=&vr"(nh), "=&vr"(mh), "=&vr"(nl), "=&vr"(ml)
            : "vr"(odd), "vr"(w), "vr"(a), "vr"(b));
        vuint64m1_t product = finish_product(mh, ml, m, q, ns, n7, n64, n764, vl);
        odd = finish_product(nh, nl, m, q, ns, n7, n64, n764, vl);
        __riscv_vse64_v_u64m1(s0 + i, add_mod(__riscv_vle64_v_u64m1(s0 + i, vl), product, q, vl), vl);
        vuint64m1_t upper = add_mod(even, odd, q, vl);
        vuint64m1_t lower = __riscv_vsub_vv_u64m1(__riscv_vadd_vv_u64m1(even, q, vl), odd, vl);
        lower = __riscv_vsub_vv_u64m1_mu(__riscv_vmsgeu_vv_u64m1_b64(lower, q, vl), lower, lower, q, vl);
        mac_tile(s0 + half + i, d0 + half + i, k00 + half + i, m, q, ns, n7, n64, n764, vl);
        mac_tile(s1 + i, d0 + i, k01 + i, m, q, ns, n7, n64, n764, vl);
        mac_tile(s1 + half + i, d0 + half + i, k01 + half + i, m, q, ns, n7, n64, n764, vl);
        if (mode == 2) {
            __riscv_vse64_v_u64m1(d1 + i, upper, vl);
            __riscv_vse64_v_u64m1(d1 + half + i, lower, vl);
        } else {
            resident_mac(s0 + i, upper, k10 + i, m, q, ns, n7, n64, n764, vl);
            resident_mac(s0 + half + i, lower, k10 + half + i, m, q, ns, n7, n64, n764, vl);
            resident_mac(s1 + i, upper, k11 + i, m, q, ns, n7, n64, n764, vl);
            resident_mac(s1 + half + i, lower, k11 + half + i, m, q, ns, n7, n64, n764, vl);
        }
        i += vl;
    }
}
