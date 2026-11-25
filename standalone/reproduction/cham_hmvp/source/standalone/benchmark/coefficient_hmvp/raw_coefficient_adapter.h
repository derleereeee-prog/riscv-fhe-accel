#ifndef COEFFICIENT_HMVP_RAW_COEFFICIENT_ADAPTER_H
#define COEFFICIENT_HMVP_RAW_COEFFICIENT_ADAPTER_H

#include "raw_qp_rescale.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace coefficient_hmvp {

struct RawRnsLweSample {
    uint32_t ringDimension{};
    uint32_t coefficientIndex{};
    std::vector<uint64_t> moduli;
    // Tower-major vectors, one ringDimension-length vector per retained prime.
    std::vector<uint64_t> a;
    std::vector<uint64_t> b;

    uint64_t& A(size_t tower, uint32_t coefficient);
    const uint64_t& A(size_t tower, uint32_t coefficient) const;
};

// Adapt a normalized two-component raw Q-basis RLWE ciphertext to the existing
// backend-independent scalar extraction leaf.  Component 0 supplies b and
// component 1 supplies the negacyclic LWE vector a.
RawRnsLweSample ExtractCoefficientRawRnsScalar(const RawRnsCiphertext& input,
                                               uint32_t coefficientIndex);

// Lift an extracted sample back into a sparse two-component Q-basis RLWE
// ciphertext under the same coefficient-domain secret convention.
RawRnsCiphertext LiftRawRnsLweToRlweScalar(const RawRnsLweSample& sample);

// Selected raw backend. RVV builds compare every extracted/lifted residue
// against the scalar leaves before returning.
RawRnsLweSample ExtractCoefficientRawRns(const RawRnsCiphertext& input,
                                         uint32_t coefficientIndex);
RawRnsCiphertext LiftRawRnsLweToRlwe(const RawRnsLweSample& sample);
const char* RawCoefficientBackendName();
uint64_t RawCoefficientRvvExtractionCalls();
uint64_t RawCoefficientRvvLiftCalls();

// Direct raw phase oracle.  secret is tower-major and contains one canonical
// coefficient-domain secret polynomial for every input modulus.
bool VerifyRawExtractedPhase(const RawRnsCiphertext& source,
                             const std::vector<uint64_t>& secret,
                             const RawRnsLweSample& sample);

bool VerifyRawLiftedPhase(const RawRnsCiphertext& source,
                          const RawRnsCiphertext& lifted,
                          const std::vector<uint64_t>& secret,
                          const RawRnsLweSample& sample);

}  // namespace coefficient_hmvp

#endif  // COEFFICIENT_HMVP_RAW_COEFFICIENT_ADAPTER_H
