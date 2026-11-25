#include "raw_ntt_rvv.h"

#include <riscv_vector.h>

#include "../../kernels/pmul/barrett_rvv.h"

static uint64_t g_raw_ntt_rvv_calls;

static uint64_t barrett_mu(uint64_t q, int* n_shift, int* n7,
                           int* n64, int* n764) {
    const int msb = 64 - __builtin_clzll(q);
    *n_shift = msb - 2;
    *n7 = *n_shift + 7;
    *n64 = 64 - *n_shift;
    *n764 = 64 - *n7;
    return (uint64_t)((((__uint128_t)1) << (2 * msb + 3)) / q);
}

static void parameters(uint64_t q, uint64_t* mu, int* n_shift, int* n7,
                       int* n64, int* n764) {
    *mu = barrett_mu(q, n_shift, n7, n64, n764);
}

static vuint64m1_t barrett_multiply_vl(vuint64m1_t lhs, vuint64m1_t rhs,
                                       vuint64m1_t mu, vuint64m1_t modulus,
                                       int n_shift, int n7, int n64, int n764,
                                       size_t vl) {
    const vuint64m1_t highProduct = __riscv_vmulhu_vv_u64m1(lhs, rhs, vl);
    const vuint64m1_t lowProduct = __riscv_vmul_vv_u64m1(lhs, rhs, vl);
    const vuint64m1_t x1 = __riscv_vor_vv_u64m1(
        __riscv_vsrl_vx_u64m1(lowProduct, n_shift, vl),
        __riscv_vsll_vx_u64m1(highProduct, n64, vl), vl);
    const vuint64m1_t highMuProduct = __riscv_vmulhu_vv_u64m1(x1, mu, vl);
    const vuint64m1_t lowMuProduct = __riscv_vmul_vv_u64m1(x1, mu, vl);
    const vuint64m1_t quotientEstimate = __riscv_vor_vv_u64m1(
        __riscv_vsrl_vx_u64m1(lowMuProduct, n7, vl),
        __riscv_vsll_vx_u64m1(highMuProduct, n764, vl), vl);
    const vuint64m1_t roundedQuotient =
        __riscv_vmul_vv_u64m1(quotientEstimate, modulus, vl);
    vuint64m1_t result = __riscv_vsub_vv_u64m1(lowProduct, roundedQuotient, vl);
    vbool64_t atLeastModulus = __riscv_vmsgeu_vv_u64m1_b64(result, modulus, vl);
    result = __riscv_vsub_vv_u64m1_mu(atLeastModulus, result, result, modulus, vl);
    atLeastModulus = __riscv_vmsgeu_vv_u64m1_b64(result, modulus, vl);
    return __riscv_vsub_vv_u64m1_mu(atLeastModulus, result, result, modulus, vl);
}

void coefficient_hmvp_raw_ntt_mul_vectors_rvv(const uint64_t* lhs,
                                               const uint64_t* rhs,
                                               uint64_t* output,
                                               size_t count,
                                               uint64_t modulus) {
    uint64_t mu;
    int n_shift;
    int n7;
    int n64;
    int n764;
    parameters(modulus, &mu, &n_shift, &n7, &n64, &n764);
    barrett_mul_rvv_u64m1(lhs, rhs, output, count, modulus, mu,
                          n_shift, n7, n64, n764);
}

void coefficient_hmvp_raw_ntt_mul_scalar_rvv(uint64_t* values,
                                              uint64_t scalar,
                                              size_t count,
                                              uint64_t modulus) {
    uint64_t mu;
    int n_shift;
    int n7;
    int n64;
    int n764;
    parameters(modulus, &mu, &n_shift, &n7, &n64, &n764);
    barrett_mul_scalar_rvv_u64m1(values, scalar, count, modulus, mu,
                                 n_shift, n7, n64, n764);
}

void coefficient_hmvp_raw_ntt_stage_rvv(uint64_t* values,
                                        const uint64_t* twiddles,
                                        size_t count,
                                        size_t half_length,
                                        uint64_t modulus) {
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
            const vuint64m1_t even =
                __riscv_vle64_v_u64m1(values + block + lane, vl);
            const vuint64m1_t oddInput = __riscv_vle64_v_u64m1(
                values + block + half_length + lane, vl);
            const vuint64m1_t twiddle =
                __riscv_vle64_v_u64m1(twiddles + lane, vl);
            const vuint64m1_t q = __riscv_vmv_v_x_u64m1(modulus, vl);
            const vuint64m1_t barrettMu = __riscv_vmv_v_x_u64m1(mu, vl);
            const vuint64m1_t odd = barrett_multiply_vl(
                oddInput, twiddle, barrettMu, q, n_shift, n7, n64, n764, vl);

            vuint64m1_t sum = __riscv_vadd_vv_u64m1(even, odd, vl);
            vbool64_t ge_q = __riscv_vmsgeu_vv_u64m1_b64(sum, q, vl);
            sum = __riscv_vsub_vv_u64m1_mu(ge_q, sum, sum, q, vl);

            vuint64m1_t difference = __riscv_vadd_vv_u64m1(even, q, vl);
            difference = __riscv_vsub_vv_u64m1(difference, odd, vl);
            ge_q = __riscv_vmsgeu_vv_u64m1_b64(difference, q, vl);
            difference = __riscv_vsub_vv_u64m1_mu(
                ge_q, difference, difference, q, vl);

            __riscv_vse64_v_u64m1(values + block + lane, sum, vl);
            __riscv_vse64_v_u64m1(
                values + block + half_length + lane, difference, vl);
            lane += vl;
        }
    }
}

void coefficient_hmvp_raw_ntt_stage_materialized_rvv(
    uint64_t* values, const uint64_t* twiddles, uint64_t* product_scratch,
    size_t count, size_t half_length, uint64_t modulus) {
    const size_t length = half_length << 1;
    for (size_t block = 0; block < count; block += length) {
        coefficient_hmvp_raw_ntt_mul_vectors_rvv(
            values + block + half_length, twiddles, product_scratch,
            half_length, modulus);
        for (size_t lane = 0; lane < half_length;) {
            const size_t vl = __riscv_vsetvl_e64m1(half_length - lane);
            const vuint64m1_t even =
                __riscv_vle64_v_u64m1(values + block + lane, vl);
            const vuint64m1_t odd =
                __riscv_vle64_v_u64m1(product_scratch + lane, vl);
            const vuint64m1_t q = __riscv_vmv_v_x_u64m1(modulus, vl);

            vuint64m1_t sum = __riscv_vadd_vv_u64m1(even, odd, vl);
            vbool64_t ge_q = __riscv_vmsgeu_vv_u64m1_b64(sum, q, vl);
            sum = __riscv_vsub_vv_u64m1_mu(ge_q, sum, sum, q, vl);

            vuint64m1_t difference = __riscv_vadd_vv_u64m1(even, q, vl);
            difference = __riscv_vsub_vv_u64m1(difference, odd, vl);
            ge_q = __riscv_vmsgeu_vv_u64m1_b64(difference, q, vl);
            difference = __riscv_vsub_vv_u64m1_mu(
                ge_q, difference, difference, q, vl);

            __riscv_vse64_v_u64m1(values + block + lane, sum, vl);
            __riscv_vse64_v_u64m1(
                values + block + half_length + lane, difference, vl);
            lane += vl;
        }
    }
}

static void add_into_destination(vuint64m1_t* destination, vuint64m1_t addend,
                                 vuint64m1_t modulus, size_t vl) {
    vuint64m1_t sum = __riscv_vadd_vv_u64m1(*destination, addend, vl);
    const vbool64_t ge_q = __riscv_vmsgeu_vv_u64m1_b64(sum, modulus, vl);
    *destination = __riscv_vsub_vv_u64m1_mu(ge_q, sum, sum, modulus, vl);
}

void coefficient_hmvp_raw_ntt_pointwise_bitrev_first_stage_rvv(
    const uint64_t* lhs, const uint64_t* rhs,
    const uint64_t* bit_reverse_byte_offsets, uint64_t* output,
    size_t count, uint64_t modulus) {
    uint64_t mu;
    int n_shift;
    int n7;
    int n64;
    int n764;
    parameters(modulus, &mu, &n_shift, &n7, &n64, &n764);
    const size_t pairs = count >> 1;
    for (size_t lane = 0; lane < pairs;) {
        const size_t vl = __riscv_vsetvl_e64m1(pairs - lane);
        const vuint64m1_t even_offsets = __riscv_vlse64_v_u64m1(
            bit_reverse_byte_offsets + (lane << 1), 2 * sizeof(uint64_t), vl);
        const vuint64m1_t odd_offsets = __riscv_vlse64_v_u64m1(
            bit_reverse_byte_offsets + (lane << 1) + 1, 2 * sizeof(uint64_t), vl);
        const vuint64m1_t lhs_even = __riscv_vloxei64_v_u64m1(lhs, even_offsets, vl);
        const vuint64m1_t rhs_even = __riscv_vloxei64_v_u64m1(rhs, even_offsets, vl);
        const vuint64m1_t lhs_odd = __riscv_vloxei64_v_u64m1(lhs, odd_offsets, vl);
        const vuint64m1_t rhs_odd = __riscv_vloxei64_v_u64m1(rhs, odd_offsets, vl);
        const vuint64m1_t q = __riscv_vmv_v_x_u64m1(modulus, vl);
        const vuint64m1_t barrett_mu = __riscv_vmv_v_x_u64m1(mu, vl);
        const vuint64m1_t even = barrett_multiply_vl(
            lhs_even, rhs_even, barrett_mu, q, n_shift, n7, n64, n764, vl);
        const vuint64m1_t odd = barrett_multiply_vl(
            lhs_odd, rhs_odd, barrett_mu, q, n_shift, n7, n64, n764, vl);
        vuint64m1_t sum = __riscv_vadd_vv_u64m1(even, odd, vl);
        vbool64_t ge_q = __riscv_vmsgeu_vv_u64m1_b64(sum, q, vl);
        sum = __riscv_vsub_vv_u64m1_mu(ge_q, sum, sum, q, vl);
        vuint64m1_t difference = __riscv_vadd_vv_u64m1(even, q, vl);
        difference = __riscv_vsub_vv_u64m1(difference, odd, vl);
        ge_q = __riscv_vmsgeu_vv_u64m1_b64(difference, q, vl);
        difference = __riscv_vsub_vv_u64m1_mu(ge_q, difference, difference, q, vl);
        vuint64m1_t pair_indices = __riscv_vid_v_u64m1(vl);
        pair_indices = __riscv_vadd_vx_u64m1(pair_indices, lane, vl);
        const vuint64m1_t even_output_offsets =
            __riscv_vsll_vx_u64m1(pair_indices, 4, vl);
        const vuint64m1_t odd_output_offsets =
            __riscv_vadd_vx_u64m1(even_output_offsets, 8, vl);
        __riscv_vsoxei64_v_u64m1(output, even_output_offsets, sum, vl);
        __riscv_vsoxei64_v_u64m1(output, odd_output_offsets, difference, vl);
        lane += vl;
    }
}

void coefficient_hmvp_raw_ntt_final_stage_scale_twist_accumulate_rvv(
    const uint64_t* values, const uint64_t* twiddles,
    const uint64_t* scale_twist, uint64_t* destination,
    size_t count, uint64_t modulus) {
    uint64_t mu;
    int n_shift;
    int n7;
    int n64;
    int n764;
    parameters(modulus, &mu, &n_shift, &n7, &n64, &n764);
    const size_t half = count >> 1;
    for (size_t lane = 0; lane < half;) {
        const size_t vl = __riscv_vsetvl_e64m1(half - lane);
        const vuint64m1_t even = __riscv_vle64_v_u64m1(values + lane, vl);
        const vuint64m1_t odd_input = __riscv_vle64_v_u64m1(values + half + lane, vl);
        const vuint64m1_t twiddle = __riscv_vle64_v_u64m1(twiddles + lane, vl);
        const vuint64m1_t q = __riscv_vmv_v_x_u64m1(modulus, vl);
        const vuint64m1_t barrett_mu = __riscv_vmv_v_x_u64m1(mu, vl);
        const vuint64m1_t odd = barrett_multiply_vl(
            odd_input, twiddle, barrett_mu, q, n_shift, n7, n64, n764, vl);
        vuint64m1_t sum = __riscv_vadd_vv_u64m1(even, odd, vl);
        vbool64_t ge_q = __riscv_vmsgeu_vv_u64m1_b64(sum, q, vl);
        sum = __riscv_vsub_vv_u64m1_mu(ge_q, sum, sum, q, vl);
        vuint64m1_t difference = __riscv_vadd_vv_u64m1(even, q, vl);
        difference = __riscv_vsub_vv_u64m1(difference, odd, vl);
        ge_q = __riscv_vmsgeu_vv_u64m1_b64(difference, q, vl);
        difference = __riscv_vsub_vv_u64m1_mu(ge_q, difference, difference, q, vl);
        const vuint64m1_t even_factor = __riscv_vle64_v_u64m1(scale_twist + lane, vl);
        const vuint64m1_t odd_factor = __riscv_vle64_v_u64m1(scale_twist + half + lane, vl);
        sum = barrett_multiply_vl(sum, even_factor, barrett_mu, q,
                                  n_shift, n7, n64, n764, vl);
        difference = barrett_multiply_vl(difference, odd_factor, barrett_mu, q,
                                         n_shift, n7, n64, n764, vl);
        vuint64m1_t destination_even = __riscv_vle64_v_u64m1(destination + lane, vl);
        vuint64m1_t destination_odd = __riscv_vle64_v_u64m1(destination + half + lane, vl);
        add_into_destination(&destination_even, sum, q, vl);
        add_into_destination(&destination_odd, difference, q, vl);
        __riscv_vse64_v_u64m1(destination + lane, destination_even, vl);
        __riscv_vse64_v_u64m1(destination + half + lane, destination_odd, vl);
        lane += vl;
    }
}

void coefficient_hmvp_raw_ntt_rvv_mark_multiply(void) {
    ++g_raw_ntt_rvv_calls;
}

uint64_t coefficient_hmvp_raw_ntt_rvv_calls(void) {
    return g_raw_ntt_rvv_calls;
}
