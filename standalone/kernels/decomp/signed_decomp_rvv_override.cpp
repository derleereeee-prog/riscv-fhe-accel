/*
 * signed_decomp_rvv_override.cpp
 *
 * Overrides RingGSWAccumulator::SignedDigitDecompose (rgsw-acc.cpp) with an
 * RVV-vectorized implementation.
 *
 * Injection: linked before libOPENFHEbinfhe_static.a with
 *   -Wl,--allow-multiple-definition
 * The linker resolves the 'U' reference in rgsw-acc-cggi.o (AddToAccCGGI)
 * to THIS definition rather than the .a version.
 *
 * Only the vector<NativePoly> overload (used by CGGI EvalBinGate) is replaced.
 *
 * Memory layout assumption:
 *   NativeIntegerT<uint64_t> contains a single uint64_t member (m_value) with
 *   no padding, virtual functions, or other members. Therefore a NativePoly
 *   coefficient array is binary-compatible with a contiguous uint64_t array,
 *   and reinterpret_cast is safe for arithmetic purposes.
 */

#include "rgsw-acc.h"
#include "rgsw-cryptoparameters.h"
#include "signed_decomp_rvv.h"

#include <memory>
#include <vector>

namespace lbcrypto {

void RingGSWAccumulator::SignedDigitDecompose(
    const std::shared_ptr<RingGSWCryptoParams>& params,
    const std::vector<NativePoly>&              input,
    std::vector<NativePoly>&                    output) const
{
    uint64_t Q        = params->GetQ().ConvertToInt<uint64_t>();
    uint32_t gBits    = static_cast<uint32_t>(__builtin_ctz(params->GetBaseG()));
    uint32_t digitsG2 = (params->GetDigitsG() - 1) << 1;
    uint32_t N        = params->GetN();

    /* Direct access to NativePoly's underlying uint64_t storage.
     * NativeIntegerT<uint64_t> is a plain wrapper around a single uint64_t,
     * so the array layout is identical to uint64_t[N]. */
    const uint64_t *ct0 = reinterpret_cast<const uint64_t *>(&input[0][0]);
    const uint64_t *ct1 = reinterpret_cast<const uint64_t *>(&input[1][0]);

    /* Output pointer table — direct alias into NativePoly storage. */
    std::vector<uint64_t *> out_ptrs(digitsG2);
    for (uint32_t d = 0; d < digitsG2; ++d)
        out_ptrs[d] = reinterpret_cast<uint64_t *>(&output[d][0]);

    /* Working buffers for the running remainders (must be separate from input,
     * since input[0..1] may alias output during += accumulation). */
    std::vector<uint64_t> scratch0(N), scratch1(N);

    signed_decomp_rvv_u64(
        ct0, ct1,
        scratch0.data(), scratch1.data(),
        out_ptrs.data(),
        N, Q, gBits, digitsG2);
}

}  // namespace lbcrypto
