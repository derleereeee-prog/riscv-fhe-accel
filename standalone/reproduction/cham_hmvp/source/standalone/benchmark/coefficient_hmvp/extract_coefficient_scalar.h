#ifndef EXTRACT_COEFFICIENT_SCALAR_H
#define EXTRACT_COEFFICIENT_SCALAR_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Backend-independent one-tower maps in Z_q[X]/(X^N+1). Source and
// destination must each contain N canonical uint64_t residues, N must be a
// power of two, and index must be less than N.
void extract_coefficient_scalar(const uint64_t* source, uint64_t* destination,
                                uint32_t N, uint32_t index, uint64_t modulus);

void lift_extracted_lwe_scalar(const uint64_t* source, uint64_t* destination,
                               uint32_t N, uint64_t modulus);

uint64_t coefficient_hmvp_scalar_extraction_calls(void);
uint64_t coefficient_hmvp_scalar_lift_calls(void);

#ifdef __cplusplus
}
#endif

#endif
