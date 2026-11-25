// CHAM KeySwitch: inverse-NTT final tile -> QP-to-Q tile.
#include "public_cham_inverse_moddown_rvv.h"
#include <riscv_vector.h>

typedef struct {
    int shift, shift7, complement, complement7;
    uint64_t mu;
} Barrett;

static Barrett barrett(uint64_t q) {
    const int msb = 64 - __builtin_clzll(q);
    Barrett b;
    b.shift = msb - 2;
    b.shift7 = b.shift + 7;
    b.complement = 64 - b.shift;
    b.complement7 = 64 - b.shift7;
    b.mu = (uint64_t)((((__uint128_t)1) << (2 * msb + 3)) / q);
    return b;
}

static vuint64m1_t multiply(vuint64m1_t a, vuint64m1_t b, vuint64m1_t modulus,
                            vuint64m1_t mu, Barrett params, size_t vl) {
    vuint64m1_t high = __riscv_vmulhu_vv_u64m1(a, b, vl);
    vuint64m1_t low = __riscv_vmul_vv_u64m1(a, b, vl);
    vuint64m1_t x = __riscv_vor_vv_u64m1(
        __riscv_vsrl_vx_u64m1(low, params.shift, vl),
        __riscv_vsll_vx_u64m1(high, params.complement, vl), vl);
    high = __riscv_vmulhu_vv_u64m1(x, mu, vl);
    low = __riscv_vmul_vv_u64m1(x, mu, vl);
    vuint64m1_t quotient = __riscv_vor_vv_u64m1(
        __riscv_vsrl_vx_u64m1(low, params.shift7, vl),
        __riscv_vsll_vx_u64m1(high, params.complement7, vl), vl);
    vuint64m1_t result = __riscv_vsub_vv_u64m1(
        __riscv_vmul_vv_u64m1(a, b, vl),
        __riscv_vmul_vv_u64m1(quotient, modulus, vl), vl);
    result = __riscv_vsub_vv_u64m1_mu(
        __riscv_vmsgeu_vv_u64m1_b64(result, modulus, vl), result, result, modulus, vl);
    return __riscv_vsub_vv_u64m1_mu(
        __riscv_vmsgeu_vv_u64m1_b64(result, modulus, vl), result, result, modulus, vl);
}

static vuint64m1_t add_mod(vuint64m1_t a, vuint64m1_t b, vuint64m1_t q, size_t vl) {
    vuint64m1_t value = __riscv_vadd_vv_u64m1(a, b, vl);
    return __riscv_vsub_vv_u64m1_mu(
        __riscv_vmsgeu_vv_u64m1_b64(value, q, vl), value, value, q, vl);
}

static vuint64m1_t sub_mod(vuint64m1_t a, vuint64m1_t b, vuint64m1_t q, size_t vl) {
    vuint64m1_t value = __riscv_vsub_vv_u64m1(__riscv_vadd_vv_u64m1(a, q, vl), b, vl);
    return __riscv_vsub_vv_u64m1_mu(
        __riscv_vmsgeu_vv_u64m1_b64(value, q, vl), value, value, q, vl);
}

static void final_tile(uint64_t *q_data, const uint64_t *twiddles,
                       const uint64_t *scale, size_t offset, size_t half,
                       vuint64m1_t q, vuint64m1_t mu, Barrett params, size_t vl,
                       vuint64m1_t *upper, vuint64m1_t *lower) {
    const vuint64m1_t even = __riscv_vle64_v_u64m1(q_data + offset, vl);
    const vuint64m1_t odd = multiply(__riscv_vle64_v_u64m1(q_data + half + offset, vl),
                                    __riscv_vle64_v_u64m1(twiddles + offset, vl),
                                    q, mu, params, vl);
    *upper = multiply(add_mod(even, odd, q, vl),
                      __riscv_vle64_v_u64m1(scale + offset, vl), q, mu, params, vl);
    *lower = multiply(sub_mod(even, odd, q, vl),
                      __riscv_vle64_v_u64m1(scale + half + offset, vl), q, mu, params, vl);
}

static void moddown_tile(vuint64m1_t retained, const uint64_t *p_data, uint64_t *output,
                         size_t offset, uint64_t q_scalar, uint64_t p_scalar,
                         uint64_t inverse_p, vuint64m1_t q, vuint64m1_t mu,
                         Barrett params, size_t vl) {
    const vuint64m1_t special = __riscv_vle64_v_u64m1(p_data + offset, vl);
    const vbool64_t positive = __riscv_vmsleu_vx_u64m1_b64(special, p_scalar >> 1, vl);
    vuint64m1_t magnitude = __riscv_vmerge_vvm_u64m1(
        __riscv_vrsub_vx_u64m1(special, p_scalar, vl), special, positive, vl);
    for (uint64_t round = 0; round < (p_scalar >> 1) / q_scalar; ++round)
        magnitude = __riscv_vsub_vv_u64m1_mu(
            __riscv_vmsgeu_vv_u64m1_b64(magnitude, q, vl),
            magnitude, magnitude, q, vl);
    vuint64m1_t negative = __riscv_vsub_vv_u64m1(q, magnitude, vl);
    negative = __riscv_vsub_vv_u64m1_mu(
        __riscv_vmsgeu_vv_u64m1_b64(negative, q, vl), negative, negative, q, vl);
    const vuint64m1_t centered = __riscv_vmerge_vvm_u64m1(negative, magnitude, positive, vl);
    const vuint64m1_t difference = sub_mod(retained, centered, q, vl);
    const vuint64m1_t inverse = __riscv_vmv_v_x_u64m1(inverse_p, vl);
    __riscv_vse64_v_u64m1(output + offset, multiply(difference, inverse, q, mu, params, vl), vl);
}

__attribute__((noinline))
void public_cham_inverse_moddown_rvv(uint64_t *q_data, const uint64_t *p_data,
                                     uint64_t *output, const uint64_t *twiddles,
                                     const uint64_t *inverse_twist_and_n, size_t count,
                                     uint64_t q_scalar, uint64_t p_scalar,
                                     uint64_t inverse_p, unsigned mode) {
    if (count < 2 || (count & (count - 1)) || mode < 1 || mode > 3) return;
    const size_t half = count / 2;
    const Barrett params = barrett(q_scalar);
    if (mode == 1) {
        for (size_t offset = 0; offset < half;) {
            const size_t vl = __riscv_vsetvl_e64m1(half - offset);
            const vuint64m1_t q = __riscv_vmv_v_x_u64m1(q_scalar, vl);
            const vuint64m1_t mu = __riscv_vmv_v_x_u64m1(params.mu, vl);
            vuint64m1_t upper, lower;
            final_tile(q_data, twiddles, inverse_twist_and_n, offset, half,
                       q, mu, params, vl, &upper, &lower);
            __riscv_vse64_v_u64m1(q_data + offset, upper, vl);
            __riscv_vse64_v_u64m1(q_data + half + offset, lower, vl);
            offset += vl;
        }
        for (size_t offset = 0; offset < count;) {
            const size_t vl = __riscv_vsetvl_e64m1(count - offset);
            const vuint64m1_t q = __riscv_vmv_v_x_u64m1(q_scalar, vl);
            const vuint64m1_t mu = __riscv_vmv_v_x_u64m1(params.mu, vl);
            moddown_tile(__riscv_vle64_v_u64m1(q_data + offset, vl), p_data,
                         output, offset, q_scalar, p_scalar, inverse_p,
                         q, mu, params, vl);
            offset += vl;
        }
        return;
    }
    for (size_t offset = 0; offset < half;) {
        const size_t vl = __riscv_vsetvl_e64m1(half - offset);
        const vuint64m1_t q = __riscv_vmv_v_x_u64m1(q_scalar, vl);
        const vuint64m1_t mu = __riscv_vmv_v_x_u64m1(params.mu, vl);
        vuint64m1_t upper, lower;
        final_tile(q_data, twiddles, inverse_twist_and_n, offset, half,
                   q, mu, params, vl, &upper, &lower);
        if (mode == 2) {
            __riscv_vse64_v_u64m1(q_data + offset, upper, vl);
            __riscv_vse64_v_u64m1(q_data + half + offset, lower, vl);
            upper = __riscv_vle64_v_u64m1(q_data + offset, vl);
            lower = __riscv_vle64_v_u64m1(q_data + half + offset, vl);
        }
        moddown_tile(upper, p_data, output, offset, q_scalar, p_scalar,
                     inverse_p, q, mu, params, vl);
        moddown_tile(lower, p_data, output, half + offset, q_scalar, p_scalar,
                     inverse_p, q, mu, params, vl);
        offset += vl;
    }
}
