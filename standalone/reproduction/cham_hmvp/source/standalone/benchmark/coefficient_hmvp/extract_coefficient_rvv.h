#ifndef EXTRACT_COEFFICIENT_RVV_H
#define EXTRACT_COEFFICIENT_RVV_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Extract the RLWE coefficient at `index` into the LWE a-vector for one RNS
// tower in Z_q[X]/(X^N+1). N must be a power of two and index must be < N.
void extract_coefficient_rvv(const uint64_t* source, uint64_t* destination,
                             uint32_t N, uint32_t index, uint64_t modulus);

uint64_t coefficient_hmvp_rvv_extraction_calls(void);

// Reconstruct the RLWE c1 polynomial for one RNS tower from the extracted LWE
// a-vector under the same secret: dst[0]=-src[0], dst[j]=src[N-j] for j>0.
void lift_extracted_lwe_rvv(const uint64_t* source, uint64_t* destination,
                            uint32_t N, uint64_t modulus);

uint64_t coefficient_hmvp_rvv_lift_calls(void);

#ifdef __cplusplus
}
#endif

#endif
