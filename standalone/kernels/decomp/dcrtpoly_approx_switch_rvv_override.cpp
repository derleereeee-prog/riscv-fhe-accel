/*
 * Explicit instantiation of DCRTPolyImpl<BigVector>::ApproxSwitchCRTBasis
 * with the patched dcrtpoly-impl.h that calls approx_switch_crt_basis_rvv.
 *
 * This .o must be linked BEFORE libOPENFHEcore_static.a so that this
 * explicit-instantiation (STRONG) symbol overrides the library's WEAK symbol.
 */
#include "openfhe.h"
/* dcrtpoly-impl.h is NOT included by openfhe.h alone; only lattice.cpp does it.
   Include it explicitly so the template body is visible for explicit instantiation. */
#include "lattice/hal/default/dcrtpoly-impl.h"

namespace lbcrypto {

template
DCRTPolyImpl<BigVector>
DCRTPolyImpl<BigVector>::ApproxSwitchCRTBasis(
    const std::shared_ptr<ILDCRTParams<BigInteger>>& paramsQ,
    const std::shared_ptr<ILDCRTParams<BigInteger>>& paramsP,
    const std::vector<NativeInteger>&                QHatInvModq,
    const std::vector<NativeInteger>&                QHatInvModqPrecon,
    const std::vector<std::vector<NativeInteger>>&   QHatModp,
    const std::vector<DoubleNativeInt>&              modpBarrettMu) const;

}  // namespace lbcrypto
