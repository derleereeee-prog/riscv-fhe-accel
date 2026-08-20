#ifndef SIGNED_DECOMP_RVV_H
#define SIGNED_DECOMP_RVV_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * RVV-vectorized signed digit decomposition for TFHE CGGI gate bootstrapping.
 *
 * Decomposes two NativePoly coefficient arrays (ct0, ct1) into digitsG2
 * digit arrays using the approximate gadget decomposition.
 *
 * ct0[N], ct1[N]     : raw uint64_t coefficients in [0, Q)
 * scratch0[N], scratch1[N] : caller-allocated working buffers (modified)
 * output[digitsG2][N]: pre-initialized output; results are ADDED (+=)
 * Q                  : ring modulus
 * gBits              : log2(baseG), e.g. 9 for baseG=512
 * digitsG2           : (digitsG-1)*2, e.g. 4 for STD128
 */
void signed_decomp_rvv_u64(
    const uint64_t *ct0,
    const uint64_t *ct1,
    uint64_t       *scratch0,
    uint64_t       *scratch1,
    uint64_t      **output,
    uint32_t        N,
    uint64_t        Q,
    uint32_t        gBits,
    uint32_t        digitsG2
);

#ifdef __cplusplus
}
#endif

#endif /* SIGNED_DECOMP_RVV_H */
