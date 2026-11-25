#include "raw_packing_rvv.h"

#include <riscv_vector.h>

#include "../../kernels/pmul/barrett_rvv.h"

static uint64_t g_raw_packing_rvv_calls;

static uint64_t barrett_mu(uint64_t q, int* n_shift, int* n7,
                           int* n64, int* n764) {
    const int msb = 64 - __builtin_clzll(q);
    *n_shift = msb - 2;
    *n7 = *n_shift + 7;
    *n64 = 64 - *n_shift;
    *n764 = 64 - *n7;
    return (uint64_t)((((__uint128_t)1) << (2 * msb + 3)) / q);
}

void coefficient_hmvp_raw_add_sub_rvv(const uint64_t* lhs, const uint64_t* rhs,
                                       uint64_t* output, size_t count,
                                       uint64_t modulus, int subtract) {
    for (size_t offset = 0; offset < count;) {
        const size_t vl = __riscv_vsetvl_e64m1(count - offset);
        const vuint64m1_t a = __riscv_vle64_v_u64m1(lhs + offset, vl);
        const vuint64m1_t b = __riscv_vle64_v_u64m1(rhs + offset, vl);
        const vuint64m1_t q = __riscv_vmv_v_x_u64m1(modulus, vl);
        vuint64m1_t result = __riscv_vadd_vv_u64m1(a, q, vl);
        result = subtract ? __riscv_vsub_vv_u64m1(result, b, vl)
                          : __riscv_vadd_vv_u64m1(a, b, vl);
        const vbool64_t ge_q = __riscv_vmsgeu_vv_u64m1_b64(result, q, vl);
        result = __riscv_vsub_vv_u64m1_mu(ge_q, result, result, q, vl);
        __riscv_vse64_v_u64m1(output + offset, result, vl);
        offset += vl;
    }
    ++g_raw_packing_rvv_calls;
}

void coefficient_hmvp_raw_accumulate_rvv(uint64_t* destination,
                                         const uint64_t* addend, size_t count,
                                         uint64_t modulus) {
    coefficient_hmvp_raw_add_sub_rvv(destination, addend, destination, count,
                                     modulus, 0);
}

void coefficient_hmvp_raw_scale_rvv(const uint64_t* input, uint64_t* output,
                                    size_t count, uint64_t scalar,
                                    uint64_t modulus) {
    for (size_t i = 0; i < count; ++i)
        output[i] = input[i];
    int n_shift;
    int n7;
    int n64;
    int n764;
    const uint64_t mu = barrett_mu(modulus, &n_shift, &n7, &n64, &n764);
    barrett_mul_scalar_rvv_u64m1(output, scalar, count, modulus, mu,
                                 n_shift, n7, n64, n764);
    ++g_raw_packing_rvv_calls;
}

static vuint64m1_t canonical_negate(vuint64m1_t values, uint64_t modulus,
                                    size_t vl) {
    const vbool64_t nonzero = __riscv_vmsne_vx_u64m1_b64(values, 0, vl);
    const vuint64m1_t negated = __riscv_vrsub_vx_u64m1(values, modulus, vl);
    const vuint64m1_t zeros = __riscv_vmv_v_x_u64m1(0, vl);
    return __riscv_vmerge_vvm_u64m1(zeros, negated, nonzero, vl);
}

void coefficient_hmvp_raw_monomial_rvv(const uint64_t* input, uint64_t* output,
                                       uint32_t ring_dimension, uint32_t exponent,
                                       uint64_t modulus) {
    const uint64_t mask = (uint64_t)ring_dimension - 1;
    for (uint32_t offset = 0; offset < ring_dimension;) {
        const size_t vl = __riscv_vsetvl_e64m1(ring_dimension - offset);
        const vuint64m1_t positions =
            __riscv_vadd_vx_u64m1(__riscv_vid_v_u64m1(vl), offset, vl);
        vuint64m1_t source = __riscv_vadd_vx_u64m1(
            positions, ring_dimension - exponent, vl);
        source = __riscv_vand_vx_u64m1(source, mask, vl);
        const vuint64m1_t byte_offsets = __riscv_vsll_vx_u64m1(source, 3, vl);
        vuint64m1_t values = __riscv_vloxei64_v_u64m1(input, byte_offsets, vl);
        const vbool64_t wrapped = __riscv_vmsltu_vx_u64m1_b64(positions, exponent, vl);
        const vuint64m1_t negated = canonical_negate(values, modulus, vl);
        values = __riscv_vmerge_vvm_u64m1(values, negated, wrapped, vl);
        __riscv_vse64_v_u64m1(output + offset, values, vl);
        offset += (uint32_t)vl;
    }
    ++g_raw_packing_rvv_calls;
}

void coefficient_hmvp_raw_automorphism_rvv(const uint64_t* input, uint64_t* output,
                                           uint32_t ring_dimension,
                                           uint32_t inverse_index,
                                           uint64_t modulus) {
    const uint64_t ring_mask = (uint64_t)ring_dimension - 1;
    const uint64_t cyclotomic_mask = ((uint64_t)ring_dimension << 1) - 1;
    for (uint32_t offset = 0; offset < ring_dimension;) {
        const size_t vl = __riscv_vsetvl_e64m1(ring_dimension - offset);
        const vuint64m1_t positions =
            __riscv_vadd_vx_u64m1(__riscv_vid_v_u64m1(vl), offset, vl);
        vuint64m1_t exponent =
            __riscv_vmul_vx_u64m1(positions, inverse_index, vl);
        exponent = __riscv_vand_vx_u64m1(exponent, cyclotomic_mask, vl);
        const vuint64m1_t source =
            __riscv_vand_vx_u64m1(exponent, ring_mask, vl);
        const vuint64m1_t byte_offsets = __riscv_vsll_vx_u64m1(source, 3, vl);
        vuint64m1_t values = __riscv_vloxei64_v_u64m1(input, byte_offsets, vl);
        const vbool64_t negative =
            __riscv_vmsgeu_vx_u64m1_b64(exponent, ring_dimension, vl);
        const vuint64m1_t negated = canonical_negate(values, modulus, vl);
        values = __riscv_vmerge_vvm_u64m1(values, negated, negative, vl);
        __riscv_vse64_v_u64m1(output + offset, values, vl);
        offset += (uint32_t)vl;
    }
    ++g_raw_packing_rvv_calls;
}

uint64_t coefficient_hmvp_raw_packing_rvv_calls(void) {
    return g_raw_packing_rvv_calls;
}
