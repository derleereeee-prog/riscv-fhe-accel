#ifndef COEFFICIENT_HMVP_RAW_NTT_RVV_H
#define COEFFICIENT_HMVP_RAW_NTT_RVV_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void coefficient_hmvp_raw_ntt_mul_vectors_rvv(const uint64_t* lhs,
                                               const uint64_t* rhs,
                                               uint64_t* output,
                                               size_t count,
                                               uint64_t modulus);

void coefficient_hmvp_raw_ntt_mul_scalar_rvv(uint64_t* values,
                                              uint64_t scalar,
                                              size_t count,
                                              uint64_t modulus);

/* Execute all butterflies for one radix-2 stage.  The twiddle array has
 * half_length entries and is reused for every block.  The twiddle product
 * remains in an RVV register until its butterfly sum/difference is written. */
void coefficient_hmvp_raw_ntt_stage_rvv(uint64_t* values,
                                        const uint64_t* twiddles,
                                        size_t count,
                                        size_t half_length,
                                        uint64_t modulus);

/* A/B control for F1: preserve the original stage-local product
 * materialization before the same butterfly arithmetic. */
void coefficient_hmvp_raw_ntt_stage_materialized_rvv(uint64_t* values,
                                                      const uint64_t* twiddles,
                                                      uint64_t* product_scratch,
                                                      size_t count,
                                                      size_t half_length,
                                                      uint64_t modulus);

/* F3/F4 entry tile: gather two bit-reversed inputs, multiply them, and
 * immediately emit the first radix-2 butterfly.  output must not alias lhs
 * or rhs.  bit_reverse_byte_offsets has count entries. */
void coefficient_hmvp_raw_ntt_pointwise_bitrev_first_stage_rvv(
    const uint64_t* lhs, const uint64_t* rhs,
    const uint64_t* bit_reverse_byte_offsets, uint64_t* output,
    size_t count, uint64_t modulus);

/* F4 exit tile: consume the final inverse-NTT stage, apply the already
 * combined inverse-scale/twist factors, and add into destination without
 * materializing the inverse product polynomial. */
void coefficient_hmvp_raw_ntt_final_stage_scale_twist_accumulate_rvv(
    const uint64_t* values, const uint64_t* twiddles,
    const uint64_t* scale_twist, uint64_t* destination,
    size_t count, uint64_t modulus);

void coefficient_hmvp_raw_ntt_rvv_mark_multiply(void);
uint64_t coefficient_hmvp_raw_ntt_rvv_calls(void);

#ifdef __cplusplus
}
#endif

#endif  // COEFFICIENT_HMVP_RAW_NTT_RVV_H
