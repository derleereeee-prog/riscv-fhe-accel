#ifndef COEFFICIENT_HMVP_RAW_QP_RESCALE_H
#define COEFFICIENT_HMVP_RAW_QP_RESCALE_H

#include <cstddef>
#include <cstdint>
#include <vector>

namespace coefficient_hmvp {

// Flat, container-independent coefficient-domain RNS ciphertext.  Storage is
// component-major, then tower-major, then coefficient-major.  This is the
// boundary between the CHAM-compatible QP arithmetic and any future OpenFHE
// or native-RVV adapter.
struct RawRnsCiphertext {
    uint32_t ringDimension{};
    uint32_t componentCount{};
    std::vector<uint64_t> moduli;
    std::vector<uint64_t> coefficients;

    size_t Offset(uint32_t component, size_t tower, uint32_t coefficient) const;
    uint64_t& At(uint32_t component, size_t tower, uint32_t coefficient);
    const uint64_t& At(uint32_t component, size_t tower, uint32_t coefficient) const;
};

struct QpToQParameters {
    uint32_t ringDimension{};
    std::vector<uint64_t> retainedModuli;
    uint64_t specialModulus{};
};

enum class QpToQNormalization {
    // Input coefficients already came from a normalized inverse NTT.  Apply
    // only P^{-1}; this is the reusable software coefficient-domain boundary.
    kCoefficientDomain,

    // Match CHAM VPU4 immediately after its unnormalized inverse NTT.  Apply
    // (P*N)^{-1}, fusing the missing N^{-1} with special-prime removal.
    kChamVpu4UnnormalizedIntt,
};

QpToQParameters ChamV12QpParameters();

RawRnsCiphertext AllocateRawRnsCiphertext(uint32_t ringDimension,
                                           uint32_t componentCount,
                                           const std::vector<uint64_t>& moduli);

// For every component c, retained prime qi, and coefficient j, compute
//
//   (input[c,qi,j] - center_P(input[c,P,j])) * P^{-1} mod qi
//
// and additionally multiply by N^{-1} in the fused CHAM VPU4 mode.  The input
// must have exactly two RLWE components and modulus order [Q..., P].
RawRnsCiphertext RescaleQpToQScalar(const RawRnsCiphertext& input,
                                    const QpToQParameters& parameters,
                                    QpToQNormalization normalization);

// Selected build backend.  RVV builds execute the raw RVV leaf and compare
// every output coefficient against RescaleQpToQScalar before returning.
RawRnsCiphertext RescaleQpToQ(const RawRnsCiphertext& input,
                              const QpToQParameters& parameters,
                              QpToQNormalization normalization);
const char* RawQpToQBackendName();
uint64_t RawQpToQRvvCalls();

}  // namespace coefficient_hmvp

#endif  // COEFFICIENT_HMVP_RAW_QP_RESCALE_H
