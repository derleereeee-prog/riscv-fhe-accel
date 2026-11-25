#ifndef COEFFICIENT_HMVP_RAW_CHAM_HMVP_H
#define COEFFICIENT_HMVP_RAW_CHAM_HMVP_H

#include "raw_qp_rescale.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace coefficient_hmvp {

struct RawTernarySecretKey {
    uint32_t ringDimension{};
    std::vector<int8_t> coefficients;
};

RawTernarySecretKey MakeDeterministicTernarySecret(uint32_t ringDimension,
                                                   uint64_t seed);

// Encode base-2^baseModulusBits input coefficients in CHAM's augmented QP
// form: round(Q*x/t)*P in every retained-Q limb and zero in the P limb.
RawRnsCiphertext EncodeChamInputQp(const std::vector<uint64_t>& input,
                                   uint32_t baseModulusBits,
                                   const QpToQParameters& parameters);

// Reverse-negacyclic row encoding.  row[0] is placed at coefficient zero and
// -row[i] at coefficient N-i, center-lifted into every QP limb.
RawRnsCiphertext EncodeChamMatrixRowQp(const std::vector<int64_t>& row,
                                       const QpToQParameters& parameters);

// Functional symmetric raw-RLWE encryption.  The seed makes the uniform
// component and small error reproducible for validation; it is not a
// production entropy interface.
RawRnsCiphertext EncryptRawRlweSymmetric(const RawRnsCiphertext& plaintext,
                                         const RawTernarySecretKey& secret,
                                         uint64_t seed);

RawRnsCiphertext MultiplyRawRlweByPlainScalar(const RawRnsCiphertext& ciphertext,
                                              const RawRnsCiphertext& plaintext);

// Call-local experimental cache; same component/tower layout, NTT-domain values.
// Bind the returned object to this immutable ciphertext for its entire lifetime.
RawRnsCiphertext TransformRawRlweInput(const RawRnsCiphertext& ciphertext);
RawRnsCiphertext MultiplyRawRlweByPlainCachedInput(
    const RawRnsCiphertext& ciphertext, const RawRnsCiphertext& plaintext,
    const RawRnsCiphertext& transformedInput);

std::vector<uint64_t> SecretKeyRns(const RawTernarySecretKey& secret,
                                   const std::vector<uint64_t>& moduli);

// Return the Q-basis residues of c0+c1*s at one coefficient.
std::vector<uint64_t> DecryptRawRlweCoefficient(const RawRnsCiphertext& ciphertext,
                                                const RawTernarySecretKey& secret,
                                                uint32_t coefficientIndex);

// CHAM host-side Q-to-2^k decode: CRT-compose in [0,Q), then round(x*t/Q).
uint64_t DecodeChamQResidues(const std::vector<uint64_t>& residues,
                             uint32_t baseModulusBits,
                             const QpToQParameters& parameters);

}  // namespace coefficient_hmvp

#endif  // COEFFICIENT_HMVP_RAW_CHAM_HMVP_H
