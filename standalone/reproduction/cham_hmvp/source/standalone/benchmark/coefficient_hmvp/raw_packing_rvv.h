#ifndef COEFFICIENT_HMVP_RAW_PACKING_RVV_H
#define COEFFICIENT_HMVP_RAW_PACKING_RVV_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void coefficient_hmvp_raw_add_sub_rvv(const uint64_t* lhs, const uint64_t* rhs,
                                       uint64_t* output, size_t count,
                                       uint64_t modulus, int subtract);
void coefficient_hmvp_raw_accumulate_rvv(uint64_t* destination,
                                         const uint64_t* addend, size_t count,
                                         uint64_t modulus);
void coefficient_hmvp_raw_scale_rvv(const uint64_t* input, uint64_t* output,
                                    size_t count, uint64_t scalar,
                                    uint64_t modulus);
void coefficient_hmvp_raw_monomial_rvv(const uint64_t* input, uint64_t* output,
                                       uint32_t ring_dimension, uint32_t exponent,
                                       uint64_t modulus);
void coefficient_hmvp_raw_automorphism_rvv(const uint64_t* input, uint64_t* output,
                                           uint32_t ring_dimension,
                                           uint32_t inverse_index,
                                           uint64_t modulus);

uint64_t coefficient_hmvp_raw_packing_rvv_calls(void);

#ifdef __cplusplus
}
#endif

#endif  // COEFFICIENT_HMVP_RAW_PACKING_RVV_H
