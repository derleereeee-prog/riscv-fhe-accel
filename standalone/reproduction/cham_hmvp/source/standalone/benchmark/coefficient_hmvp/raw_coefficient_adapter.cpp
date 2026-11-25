#include "raw_coefficient_adapter.h"

#include "extract_coefficient_scalar.h"

#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_COEFFICIENT
#include "extract_coefficient_rvv.h"
#endif

#include <limits>
#include <stdexcept>

namespace coefficient_hmvp {
namespace {

uint64_t AddMod(uint64_t lhs, uint64_t rhs, uint64_t modulus) {
    return static_cast<uint64_t>((static_cast<__uint128_t>(lhs) + rhs) % modulus);
}

uint64_t SubtractMod(uint64_t lhs, uint64_t rhs, uint64_t modulus) {
    return lhs >= rhs ? lhs - rhs : modulus - (rhs - lhs);
}

uint64_t MultiplyMod(uint64_t lhs, uint64_t rhs, uint64_t modulus) {
    return static_cast<uint64_t>((static_cast<__uint128_t>(lhs) * rhs) % modulus);
}

void ValidateQCiphertext(const RawRnsCiphertext& input) {
    if (input.ringDimension == 0 || input.componentCount != 2 || input.moduli.empty())
        throw std::invalid_argument("raw extraction requires a two-component Q ciphertext");
    const size_t expected = static_cast<size_t>(input.componentCount) * input.moduli.size() *
                            input.ringDimension;
    if (input.coefficients.size() != expected)
        throw std::invalid_argument("raw extraction input storage size mismatch");
    for (size_t tower = 0; tower < input.moduli.size(); ++tower) {
        const uint64_t modulus = input.moduli[tower];
        if (modulus < 2 || modulus > static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))
            throw std::invalid_argument("raw extraction modulus is out of range");
        for (uint32_t component = 0; component < input.componentCount; ++component) {
            for (uint32_t coefficient = 0; coefficient < input.ringDimension; ++coefficient) {
                if (input.At(component, tower, coefficient) >= modulus)
                    throw std::invalid_argument("raw extraction input contains a non-canonical residue");
            }
        }
    }
}

}  // namespace

uint64_t& RawRnsLweSample::A(size_t tower, uint32_t coefficient) {
    if (tower >= moduli.size() || coefficient >= ringDimension)
        throw std::out_of_range("raw RNS-LWE index out of range");
    return a.at(tower * ringDimension + coefficient);
}

const uint64_t& RawRnsLweSample::A(size_t tower, uint32_t coefficient) const {
    if (tower >= moduli.size() || coefficient >= ringDimension)
        throw std::out_of_range("raw RNS-LWE index out of range");
    return a.at(tower * ringDimension + coefficient);
}

RawRnsLweSample ExtractCoefficientRawRnsScalar(const RawRnsCiphertext& input,
                                               uint32_t coefficientIndex) {
    ValidateQCiphertext(input);
    if (coefficientIndex >= input.ringDimension)
        throw std::out_of_range("raw extraction coefficient index exceeds ring dimension");

    RawRnsLweSample sample{input.ringDimension,
                          coefficientIndex,
                          input.moduli,
                          std::vector<uint64_t>(static_cast<size_t>(input.ringDimension) *
                                                input.moduli.size()),
                          std::vector<uint64_t>(input.moduli.size())};
    for (size_t tower = 0; tower < input.moduli.size(); ++tower) {
        const uint64_t* source = &input.At(1, tower, 0);
        uint64_t* destination = &sample.A(tower, 0);
        extract_coefficient_scalar(source, destination, input.ringDimension,
                                   coefficientIndex, input.moduli[tower]);
        sample.b[tower] = input.At(0, tower, coefficientIndex);
    }
    return sample;
}

RawRnsCiphertext LiftRawRnsLweToRlweScalar(const RawRnsLweSample& sample) {
    if (sample.ringDimension == 0 || sample.moduli.empty() ||
        sample.coefficientIndex >= sample.ringDimension ||
        sample.a.size() != static_cast<size_t>(sample.ringDimension) * sample.moduli.size() ||
        sample.b.size() != sample.moduli.size())
        throw std::invalid_argument("raw lift received an invalid RNS-LWE sample shape");

    auto lifted = AllocateRawRnsCiphertext(sample.ringDimension, 2, sample.moduli);
    for (size_t tower = 0; tower < sample.moduli.size(); ++tower) {
        const uint64_t modulus = sample.moduli[tower];
        if (sample.b[tower] >= modulus)
            throw std::invalid_argument("raw lift received a non-canonical b residue");
        for (uint32_t coefficient = 0; coefficient < sample.ringDimension; ++coefficient) {
            if (sample.A(tower, coefficient) >= modulus)
                throw std::invalid_argument("raw lift received a non-canonical a residue");
        }
        lifted.At(0, tower, 0) = sample.b[tower];
        lift_extracted_lwe_scalar(&sample.A(tower, 0), &lifted.At(1, tower, 0),
                                  sample.ringDimension, modulus);
    }
    return lifted;
}

RawRnsLweSample ExtractCoefficientRawRns(const RawRnsCiphertext& input,
                                         uint32_t coefficientIndex) {
#ifndef COEFFICIENT_HMVP_USE_RVV_RAW_COEFFICIENT
    return ExtractCoefficientRawRnsScalar(input, coefficientIndex);
#else
    ValidateQCiphertext(input);
    if (coefficientIndex >= input.ringDimension)
        throw std::out_of_range("raw extraction coefficient index exceeds ring dimension");
    if ((input.ringDimension & (input.ringDimension - 1)) != 0)
        throw std::invalid_argument("raw RVV extraction requires a power-of-two ring dimension");
    RawRnsLweSample sample{input.ringDimension,
                          coefficientIndex,
                          input.moduli,
                          std::vector<uint64_t>(static_cast<size_t>(input.ringDimension) *
                                                input.moduli.size()),
                          std::vector<uint64_t>(input.moduli.size())};
    for (size_t tower = 0; tower < input.moduli.size(); ++tower) {
        extract_coefficient_rvv(&input.At(1, tower, 0), &sample.A(tower, 0),
                                input.ringDimension, coefficientIndex,
                                input.moduli[tower]);
        sample.b[tower] = input.At(0, tower, coefficientIndex);
    }
#ifdef COEFFICIENT_HMVP_VERIFY_RVV_RAW_COEFFICIENT
    const RawRnsLweSample reference =
        ExtractCoefficientRawRnsScalar(input, coefficientIndex);
    if (sample.a != reference.a || sample.b != reference.b)
        throw std::runtime_error("RVV raw extraction differs from scalar reference");
#endif
    return sample;
#endif
}

RawRnsCiphertext LiftRawRnsLweToRlwe(const RawRnsLweSample& sample) {
#ifndef COEFFICIENT_HMVP_USE_RVV_RAW_COEFFICIENT
    return LiftRawRnsLweToRlweScalar(sample);
#else
    if (sample.ringDimension == 0 || sample.moduli.empty() ||
        sample.coefficientIndex >= sample.ringDimension ||
        sample.a.size() != static_cast<size_t>(sample.ringDimension) * sample.moduli.size() ||
        sample.b.size() != sample.moduli.size())
        throw std::invalid_argument("raw lift received an invalid RNS-LWE sample shape");
    if ((sample.ringDimension & (sample.ringDimension - 1)) != 0)
        throw std::invalid_argument("raw RVV lift requires a power-of-two ring dimension");
    auto lifted = AllocateRawRnsCiphertext(sample.ringDimension, 2, sample.moduli);
    for (size_t tower = 0; tower < sample.moduli.size(); ++tower) {
        const uint64_t modulus = sample.moduli[tower];
        if (sample.b[tower] >= modulus)
            throw std::invalid_argument("raw lift received a non-canonical b residue");
        for (uint32_t coefficient = 0; coefficient < sample.ringDimension; ++coefficient) {
            if (sample.A(tower, coefficient) >= modulus)
                throw std::invalid_argument("raw lift received a non-canonical a residue");
        }
        lifted.At(0, tower, 0) = sample.b[tower];
        lift_extracted_lwe_rvv(&sample.A(tower, 0), &lifted.At(1, tower, 0),
                               sample.ringDimension, modulus);
    }
#ifdef COEFFICIENT_HMVP_VERIFY_RVV_RAW_COEFFICIENT
    const RawRnsCiphertext reference = LiftRawRnsLweToRlweScalar(sample);
    if (lifted.coefficients != reference.coefficients)
        throw std::runtime_error("RVV raw lift differs from scalar reference");
#endif
    return lifted;
#endif
}

const char* RawCoefficientBackendName() {
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_COEFFICIENT
    return "rvv";
#else
    return "scalar";
#endif
}

uint64_t RawCoefficientRvvExtractionCalls() {
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_COEFFICIENT
    return coefficient_hmvp_rvv_extraction_calls();
#else
    return 0;
#endif
}

uint64_t RawCoefficientRvvLiftCalls() {
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_COEFFICIENT
    return coefficient_hmvp_rvv_lift_calls();
#else
    return 0;
#endif
}

bool VerifyRawExtractedPhase(const RawRnsCiphertext& source,
                             const std::vector<uint64_t>& secret,
                             const RawRnsLweSample& sample) {
    try {
        ValidateQCiphertext(source);
    }
    catch (const std::invalid_argument&) {
        return false;
    }
    if (sample.ringDimension != source.ringDimension ||
        sample.coefficientIndex >= source.ringDimension || sample.moduli != source.moduli ||
        sample.a.size() != static_cast<size_t>(source.ringDimension) * source.moduli.size() ||
        sample.b.size() != source.moduli.size() || secret.size() != sample.a.size())
        return false;

    const uint32_t index = sample.coefficientIndex;
    const uint32_t ringDimension = source.ringDimension;
    for (size_t tower = 0; tower < source.moduli.size(); ++tower) {
        const uint64_t modulus = source.moduli[tower];
        if (sample.b[tower] >= modulus)
            return false;
        uint64_t lwePhase = sample.b[tower];
        for (uint32_t coefficient = 0; coefficient < ringDimension; ++coefficient) {
            const uint64_t secretCoefficient = secret[tower * ringDimension + coefficient];
            if (secretCoefficient >= modulus || sample.A(tower, coefficient) >= modulus)
                return false;
            lwePhase = SubtractMod(
                lwePhase, MultiplyMod(sample.A(tower, coefficient), secretCoefficient, modulus),
                modulus);
        }

        uint64_t productCoefficient = 0;
        for (uint32_t secretIndex = 0; secretIndex <= index; ++secretIndex) {
            productCoefficient = AddMod(
                productCoefficient,
                MultiplyMod(source.At(1, tower, index - secretIndex),
                            secret[tower * ringDimension + secretIndex], modulus),
                modulus);
        }
        for (uint32_t secretIndex = index + 1; secretIndex < ringDimension; ++secretIndex) {
            productCoefficient = SubtractMod(
                productCoefficient,
                MultiplyMod(source.At(1, tower, ringDimension + index - secretIndex),
                            secret[tower * ringDimension + secretIndex], modulus),
                modulus);
        }
        const uint64_t rlwePhase =
            AddMod(source.At(0, tower, index), productCoefficient, modulus);
        if (lwePhase != rlwePhase)
            return false;
    }
    return true;
}

bool VerifyRawLiftedPhase(const RawRnsCiphertext& source,
                          const RawRnsCiphertext& lifted,
                          const std::vector<uint64_t>& secret,
                          const RawRnsLweSample& sample) {
    try {
        ValidateQCiphertext(source);
        ValidateQCiphertext(lifted);
    }
    catch (const std::invalid_argument&) {
        return false;
    }
    if (source.ringDimension != lifted.ringDimension || source.moduli != lifted.moduli ||
        sample.ringDimension != source.ringDimension ||
        sample.coefficientIndex >= source.ringDimension || sample.moduli != source.moduli ||
        secret.size() != static_cast<size_t>(source.ringDimension) * source.moduli.size())
        return false;

    for (size_t tower = 0; tower < source.moduli.size(); ++tower) {
        const uint64_t modulus = source.moduli[tower];
        uint64_t sourceProduct = 0;
        const uint32_t index = sample.coefficientIndex;
        for (uint32_t secretIndex = 0; secretIndex <= index; ++secretIndex) {
            const uint64_t secretCoefficient = secret[tower * source.ringDimension + secretIndex];
            if (secretCoefficient >= modulus)
                return false;
            sourceProduct = AddMod(
                sourceProduct,
                MultiplyMod(source.At(1, tower, index - secretIndex), secretCoefficient, modulus),
                modulus);
        }
        for (uint32_t secretIndex = index + 1; secretIndex < source.ringDimension;
             ++secretIndex) {
            sourceProduct = SubtractMod(
                sourceProduct,
                MultiplyMod(source.At(1, tower, source.ringDimension + index - secretIndex),
                            secret[tower * source.ringDimension + secretIndex], modulus),
                modulus);
        }
        const uint64_t sourcePhase =
            AddMod(source.At(0, tower, index), sourceProduct, modulus);

        uint64_t liftedProduct = MultiplyMod(
            lifted.At(1, tower, 0), secret[tower * lifted.ringDimension], modulus);
        for (uint32_t coefficient = 1; coefficient < lifted.ringDimension; ++coefficient) {
            liftedProduct = SubtractMod(
                liftedProduct,
                MultiplyMod(lifted.At(1, tower, coefficient),
                            secret[tower * lifted.ringDimension +
                                   lifted.ringDimension - coefficient],
                            modulus),
                modulus);
        }
        // The lifted phase at coefficient zero is c0[0] plus the constant
        // coefficient of c1*s.  The index expression above uses N-i modulo N.
        const uint64_t liftedPhase = AddMod(lifted.At(0, tower, 0), liftedProduct, modulus);
        if (sourcePhase != liftedPhase)
            return false;
        for (uint32_t coefficient = 1; coefficient < lifted.ringDimension; ++coefficient) {
            if (lifted.At(0, tower, coefficient) != 0)
                return false;
        }
    }
    return true;
}

}  // namespace coefficient_hmvp
