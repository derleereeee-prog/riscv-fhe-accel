// lwe_keyswitch_rvv_override.cpp
//
// Vectorizes the TFHE LWE key-switch inner loop, which OpenFHE writes as a
// manual scalar element loop (lwe-pke.cpp KeySwitch):
//
//     for (size_t k = 0; k < n; ++k)
//         a[k].ModSubFastEq(refAj[k], Q);     // <-- scalar, NOT NativeVector op
//
// This is a full n-dim ModSub of `a -= refAj (mod Q)`, called N*digitCount
// times per gate bootstrap. Because it is hand-written as a per-element loop,
// our NativeVector ModSub injection does NOT intercept it — so the LWE
// key-switch was previously left scalar. Rodrigues (TCHES 2025) did not touch
// TFHE at all, so this is a net-new optimization.
//
// Injection: override LWEEncryptionScheme::KeySwitch (faithful copy of the
// original) with the inner loop replaced by modsub_rvv_u64. Linked with
// -Wl,--allow-multiple-definition so this definition wins over the .a's.
//
// First call performs a scalar-vs-RVV self-check on the real input and prints
// OK/FAIL, so correctness is verified at runtime without needing the secret key.

#include "binfhecontext.h"

#include <cmath>
#include <cstdint>
#include <cstdio>

extern "C" void modsub_rvv_u64(uint64_t* a, const uint64_t* b, uint64_t* out,
                               size_t n, uint64_t q);

namespace lbcrypto {

LWECiphertext LWEEncryptionScheme::KeySwitch(const std::shared_ptr<LWECryptoParams>& params,
                                             ConstLWESwitchingKey& K,
                                             ConstLWECiphertext& ctQN) const {
    const size_t n(params->Getn());
    const size_t N(params->GetN());
    NativeInteger Q(params->GetqKS());
    NativeInteger::Integer baseKS(params->GetBaseKS());
    const auto digitCount =
        static_cast<size_t>(std::ceil(log(Q.ConvertToDouble()) / log(static_cast<double>(baseKS))));
    const uint64_t Qv = Q.ConvertToInt<uint64_t>();

    static int checked = 0;

    NativeVector a(n, Q);
    NativeInteger b(ctQN->GetB());
    uint64_t* aptr = reinterpret_cast<uint64_t*>(&a[0]);

    for (size_t i = 0; i < N; ++i) {
        auto& refA = K->GetElementsA()[i];
        auto& refB = K->GetElementsB()[i];
        NativeInteger::Integer atmp(ctQN->GetA(i).ConvertToInt());
        for (size_t j = 0; j < digitCount; ++j) {
            const auto a0 = (atmp % baseKS);
            atmp /= baseKS;
            b.ModSubFastEq(refB[a0][j], Q);

            const NativeVector& refAj = refA[a0][j];
            const uint64_t* rptr = reinterpret_cast<const uint64_t*>(&refAj[0]);

            if (!checked) {
                // self-check on the real input: scalar reference vs RVV
                NativeVector aref(a), arvv(a);
                for (size_t k = 0; k < n; ++k)
                    aref[k].ModSubFastEq(refAj[k], Q);
                uint64_t* rvvp = reinterpret_cast<uint64_t*>(&arvv[0]);
                modsub_rvv_u64(rvvp, rptr, rvvp, n, Qv);
                int ok = 1;
                for (size_t k = 0; k < n; ++k)
                    if (aref[k] != arvv[k]) { ok = 0; break; }
                printf("[LWE-KeySwitch RVV] self-check: %s\n", ok ? "OK" : "FAIL");
                checked = 1;
            }

            // a = (a - refAj) mod Q, vectorized
            modsub_rvv_u64(aptr, rptr, aptr, n, Qv);
        }
    }
    return std::make_shared<LWECiphertextImpl>(std::move(a), b);
}

}  // namespace lbcrypto
