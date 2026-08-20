#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Vectorized ApproxSwitchCRTBasis inner loop.
 *
 * Computes for each output limb j and each coefficient ri:
 *   dst[j][ri] = (Σ_i src[i][ri] * inv[i] mod qi[i] * hat_modp[i][j]) mod pj[j]
 *
 * Algorithm:
 *   Pass 1: x[i][ri] = src[i][ri] * inv[i] mod qi[i]  (vector Barrett, all i)
 *   Pass 2: for each j: acc128[ri] = Σ_i x[i][ri] * hat_modp[i][j]
 *                        dst[j][ri] = acc128[ri] mod pj[j]  (vector Barrett128)
 *
 * Parameters:
 *   src       - [sizeQ] pointers, each to N uint64_t (input limb data)
 *   inv       - QHatInvModq[sizeQ]
 *   precon    - QHatInvModqPrecon[sizeQ]  (Barrett precon for inv[i] mod qi[i])
 *   qi        - input moduli [sizeQ]
 *   hat_modp  - [sizeQ] pointers, each to sizeP uint64_t (QHatModp[i][0..sizeP-1])
 *   mu_lo/hi  - low/high 64 bits of modpBarrettMu [sizeP]
 *   pj        - output moduli [sizeP]
 *   dst       - [sizeP] pointers, each to N uint64_t (output)
 *   N         - ring dimension
 *   sizeQ     - number of input limbs
 *   sizeP     - number of output limbs
 */
void approx_switch_crt_basis_rvv(
    const uint64_t * const * src,
    const uint64_t *         inv,
    const uint64_t *         precon,
    const uint64_t *         qi,
    const uint64_t * const * hat_modp,
    const uint64_t *         mu_lo,
    const uint64_t *         mu_hi,
    const uint64_t *         pj,
    uint64_t       * const * dst,
    uint32_t N, uint32_t sizeQ, uint32_t sizeP
);

#ifdef __cplusplus
}
#endif
