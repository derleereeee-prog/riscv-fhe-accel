#include "raw_qp_rescale.h"

#include <limits>
#include <numeric>
#include <stdexcept>
#include <string>

#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_QP_TO_Q
#include "raw_qp_rescale_rvv.h"
#endif

namespace coefficient_hmvp {
namespace {

uint64_t MultiplyMod(uint64_t lhs, uint64_t rhs, uint64_t modulus) {
    return static_cast<uint64_t>((static_cast<__uint128_t>(lhs) * rhs) % modulus);
}

uint64_t InverseMod(uint64_t value, uint64_t modulus) {
    if (modulus < 2 || modulus > static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))
        throw std::invalid_argument("QP-to-Q modulus must be in [2, INT64_MAX]");

    int64_t oldR = static_cast<int64_t>(value % modulus);
    int64_t r = static_cast<int64_t>(modulus);
    __int128_t oldS = 1;
    __int128_t s = 0;
    while (r != 0) {
        const int64_t quotient = oldR / r;
        const int64_t nextR = oldR - quotient * r;
        oldR = r;
        r = nextR;
        const __int128_t nextS = oldS - static_cast<__int128_t>(quotient) * s;
        oldS = s;
        s = nextS;
    }
    if (oldR != 1)
        throw std::invalid_argument("QP-to-Q scale is not invertible modulo a retained prime");

    __int128_t reduced = oldS % static_cast<__int128_t>(modulus);
    if (reduced < 0)
        reduced += modulus;
    return static_cast<uint64_t>(reduced);
}

uint64_t CenteredSpecialResidueModuloQ(uint64_t specialResidue,
                                       uint64_t specialModulus,
                                       uint64_t retainedModulus) {
    const uint64_t half = specialModulus >> 1;
    if (specialResidue <= half)
        return specialResidue % retainedModulus;

    const uint64_t magnitude = (specialModulus - specialResidue) % retainedModulus;
    return magnitude == 0 ? 0 : retainedModulus - magnitude;
}

void ValidateInput(const RawRnsCiphertext& input, const QpToQParameters& parameters) {
    if (parameters.ringDimension == 0)
        throw std::invalid_argument("QP-to-Q ring dimension must be nonzero");
    if (parameters.retainedModuli.empty())
        throw std::invalid_argument("QP-to-Q requires at least one retained modulus");
    if (parameters.specialModulus < 3 || (parameters.specialModulus & 1) == 0)
        throw std::invalid_argument("QP-to-Q special modulus must be odd and at least three");
    if (input.ringDimension != parameters.ringDimension)
        throw std::invalid_argument("QP-to-Q input ring dimension mismatch");
    if (input.componentCount != 2)
        throw std::invalid_argument("QP-to-Q requires a two-component RLWE ciphertext");

    std::vector<uint64_t> expectedModuli = parameters.retainedModuli;
    expectedModuli.push_back(parameters.specialModulus);
    if (input.moduli != expectedModuli)
        throw std::invalid_argument("QP-to-Q input modulus order must be [Q..., P]");

    const size_t expectedSize = static_cast<size_t>(input.componentCount) *
                                input.moduli.size() * input.ringDimension;
    if (input.coefficients.size() != expectedSize)
        throw std::invalid_argument("QP-to-Q input storage size mismatch");

    for (size_t tower = 0; tower < input.moduli.size(); ++tower) {
        const uint64_t modulus = input.moduli[tower];
        if (modulus < 2 || modulus > static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))
            throw std::invalid_argument("QP-to-Q modulus must be in [2, INT64_MAX]");
        for (uint32_t component = 0; component < input.componentCount; ++component) {
            for (uint32_t coefficient = 0; coefficient < input.ringDimension; ++coefficient) {
                if (input.At(component, tower, coefficient) >= modulus)
                    throw std::invalid_argument("QP-to-Q input contains a non-canonical residue");
            }
        }
    }

    for (const uint64_t modulus : parameters.retainedModuli) {
        if (std::gcd(parameters.specialModulus, modulus) != 1)
            throw std::invalid_argument("special and retained moduli must be coprime");
    }
}

}  // namespace

size_t RawRnsCiphertext::Offset(uint32_t component, size_t tower,
                                uint32_t coefficient) const {
    if (component >= componentCount || tower >= moduli.size() ||
        coefficient >= ringDimension)
        throw std::out_of_range("raw RNS ciphertext index out of range");
    return (static_cast<size_t>(component) * moduli.size() + tower) * ringDimension +
           coefficient;
}

uint64_t& RawRnsCiphertext::At(uint32_t component, size_t tower,
                              uint32_t coefficient) {
    return coefficients.at(Offset(component, tower, coefficient));
}

const uint64_t& RawRnsCiphertext::At(uint32_t component, size_t tower,
                                    uint32_t coefficient) const {
    return coefficients.at(Offset(component, tower, coefficient));
}

QpToQParameters ChamV12QpParameters() {
    // CHAM v1.2.0, commit 8d56340c907d54191dac9455a5f03129b53e3c8d.
    return {4096,
            {(1ULL << 34) | (1ULL << 27) | 1ULL,
             (1ULL << 34) | (1ULL << 19) | 1ULL},
            (1ULL << 38) | (1ULL << 23) | 1ULL};
}

RawRnsCiphertext AllocateRawRnsCiphertext(uint32_t ringDimension,
                                           uint32_t componentCount,
                                           const std::vector<uint64_t>& moduli) {
    if (ringDimension == 0 || componentCount == 0 || moduli.empty())
        throw std::invalid_argument("raw RNS ciphertext dimensions must be nonzero");
    const size_t towerCoefficients = static_cast<size_t>(ringDimension) * moduli.size();
    if (towerCoefficients > std::numeric_limits<size_t>::max() / componentCount)
        throw std::overflow_error("raw RNS ciphertext allocation size overflow");
    return {ringDimension, componentCount, moduli,
            std::vector<uint64_t>(towerCoefficients * componentCount)};
}

RawRnsCiphertext RescaleQpToQScalar(const RawRnsCiphertext& input,
                                    const QpToQParameters& parameters,
                                    QpToQNormalization normalization) {
    ValidateInput(input, parameters);
    if (normalization != QpToQNormalization::kCoefficientDomain &&
        normalization != QpToQNormalization::kChamVpu4UnnormalizedIntt)
        throw std::invalid_argument("unknown QP-to-Q normalization mode");
    RawRnsCiphertext output = AllocateRawRnsCiphertext(
        parameters.ringDimension, input.componentCount, parameters.retainedModuli);
    const size_t specialTower = parameters.retainedModuli.size();

    for (size_t tower = 0; tower < parameters.retainedModuli.size(); ++tower) {
        const uint64_t modulus = parameters.retainedModuli[tower];
        uint64_t scaleInverse = InverseMod(parameters.specialModulus % modulus, modulus);
        if (normalization == QpToQNormalization::kChamVpu4UnnormalizedIntt) {
            scaleInverse = MultiplyMod(
                scaleInverse, InverseMod(parameters.ringDimension % modulus, modulus), modulus);
        }

        for (uint32_t component = 0; component < input.componentCount; ++component) {
            for (uint32_t coefficient = 0; coefficient < input.ringDimension; ++coefficient) {
                const uint64_t retained = input.At(component, tower, coefficient);
                const uint64_t special = input.At(component, specialTower, coefficient);
                const uint64_t centered = CenteredSpecialResidueModuloQ(
                    special, parameters.specialModulus, modulus);
                const uint64_t difference = retained >= centered
                                                ? retained - centered
                                                : modulus - (centered - retained);
                output.At(component, tower, coefficient) =
                    MultiplyMod(difference, scaleInverse, modulus);
            }
        }
    }
    return output;
}

RawRnsCiphertext RescaleQpToQ(const RawRnsCiphertext& input,
                              const QpToQParameters& parameters,
                              QpToQNormalization normalization) {
#ifndef COEFFICIENT_HMVP_USE_RVV_RAW_QP_TO_Q
    return RescaleQpToQScalar(input, parameters, normalization);
#else
    ValidateInput(input, parameters);
    if (normalization != QpToQNormalization::kCoefficientDomain &&
        normalization != QpToQNormalization::kChamVpu4UnnormalizedIntt)
        throw std::invalid_argument("unknown QP-to-Q normalization mode");

    RawRnsCiphertext output = AllocateRawRnsCiphertext(
        parameters.ringDimension, input.componentCount, parameters.retainedModuli);
    const size_t specialTower = parameters.retainedModuli.size();
    for (size_t tower = 0; tower < parameters.retainedModuli.size(); ++tower) {
        const uint64_t modulus = parameters.retainedModuli[tower];
        uint64_t scaleInverse = InverseMod(parameters.specialModulus % modulus, modulus);
        if (normalization == QpToQNormalization::kChamVpu4UnnormalizedIntt) {
            scaleInverse = MultiplyMod(
                scaleInverse, InverseMod(parameters.ringDimension % modulus, modulus), modulus);
        }
        for (uint32_t component = 0; component < input.componentCount; ++component) {
            coefficient_hmvp_raw_qp_to_q_rvv(
                &input.coefficients[input.Offset(component, tower, 0)],
                &input.coefficients[input.Offset(component, specialTower, 0)],
                &output.coefficients[output.Offset(component, tower, 0)],
                parameters.ringDimension, modulus, parameters.specialModulus,
                scaleInverse);
        }
    }

#ifdef COEFFICIENT_HMVP_VERIFY_RVV_RAW_QP_TO_Q
    const RawRnsCiphertext reference =
        RescaleQpToQScalar(input, parameters, normalization);
    if (output.coefficients != reference.coefficients)
        throw std::runtime_error("RVV QP-to-Q output differs from scalar reference");
#endif
    return output;
#endif
}

const char* RawQpToQBackendName() {
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_QP_TO_Q
    return "rvv";
#else
    return "scalar";
#endif
}

uint64_t RawQpToQRvvCalls() {
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_QP_TO_Q
    return coefficient_hmvp_raw_qp_to_q_rvv_calls();
#else
    return 0;
#endif
}

}  // namespace coefficient_hmvp
