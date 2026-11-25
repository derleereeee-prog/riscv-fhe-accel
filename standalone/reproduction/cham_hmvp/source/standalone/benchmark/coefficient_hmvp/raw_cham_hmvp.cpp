#include "raw_cham_hmvp.h"
#include "raw_ntt_scalar.h"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace coefficient_hmvp {
namespace {

uint64_t AddMod(uint64_t lhs, uint64_t rhs, uint64_t modulus) {
    const uint64_t threshold = modulus - rhs;
    return lhs >= threshold ? lhs - threshold : lhs + rhs;
}

uint64_t SubtractMod(uint64_t lhs, uint64_t rhs, uint64_t modulus) {
    return lhs >= rhs ? lhs - rhs : modulus - (rhs - lhs);
}

uint64_t MultiplyMod(uint64_t lhs, uint64_t rhs, uint64_t modulus) {
    return static_cast<uint64_t>((static_cast<__uint128_t>(lhs) * rhs) % modulus);
}

uint64_t InverseMod(uint64_t value, uint64_t modulus) {
    __int128_t oldR = value % modulus;
    __int128_t r = modulus;
    __int128_t oldS = 1;
    __int128_t s = 0;
    while (r != 0) {
        const __int128_t quotient = oldR / r;
        const __int128_t nextR = oldR - quotient * r;
        oldR = r;
        r = nextR;
        const __int128_t nextS = oldS - quotient * s;
        oldS = s;
        s = nextS;
    }
    if (oldR != 1)
        throw std::invalid_argument("raw CHAM modular inverse does not exist");
    oldS %= static_cast<__int128_t>(modulus);
    if (oldS < 0)
        oldS += modulus;
    return static_cast<uint64_t>(oldS);
}

uint64_t SignedMod(int64_t value, uint64_t modulus) {
    if (value >= 0)
        return static_cast<uint64_t>(value) % modulus;
    const uint64_t magnitude = static_cast<uint64_t>(-(static_cast<__int128_t>(value))) % modulus;
    return magnitude == 0 ? 0 : modulus - magnitude;
}

uint64_t SplitMix64(uint64_t& state) {
    uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

std::vector<uint64_t> QpModuli(const QpToQParameters& parameters) {
    if (parameters.ringDimension == 0 || parameters.retainedModuli.size() != 2 ||
        parameters.specialModulus < 3)
        throw std::invalid_argument("raw CHAM requires two Q primes and one P prime");
    std::vector<uint64_t> moduli = parameters.retainedModuli;
    moduli.push_back(parameters.specialModulus);
    return moduli;
}

void ValidatePolynomial(const RawRnsCiphertext& polynomial, uint32_t componentCount) {
    if (polynomial.ringDimension == 0 || polynomial.componentCount != componentCount ||
        polynomial.moduli.empty())
        throw std::invalid_argument("raw CHAM polynomial shape mismatch");
    const size_t expected = static_cast<size_t>(componentCount) * polynomial.moduli.size() *
                            polynomial.ringDimension;
    if (polynomial.coefficients.size() != expected)
        throw std::invalid_argument("raw CHAM polynomial storage mismatch");
    for (size_t tower = 0; tower < polynomial.moduli.size(); ++tower) {
        const uint64_t modulus = polynomial.moduli[tower];
        if (modulus < 2)
            throw std::invalid_argument("raw CHAM modulus must be at least two");
        for (uint32_t component = 0; component < componentCount; ++component) {
            for (uint32_t coefficient = 0; coefficient < polynomial.ringDimension;
                 ++coefficient) {
                if (polynomial.At(component, tower, coefficient) >= modulus)
                    throw std::invalid_argument("raw CHAM polynomial has non-canonical residue");
            }
        }
    }
}

void RequireSecret(const RawTernarySecretKey& secret, uint32_t ringDimension) {
    if (secret.ringDimension != ringDimension || secret.coefficients.size() != ringDimension)
        throw std::invalid_argument("raw CHAM secret shape mismatch");
    for (const int8_t coefficient : secret.coefficients) {
        if (coefficient < -1 || coefficient > 1)
            throw std::invalid_argument("raw CHAM secret must be ternary");
    }
}

uint64_t PhaseCoefficient(const RawRnsCiphertext& ciphertext,
                          const RawTernarySecretKey& secret,
                          size_t tower,
                          uint32_t index) {
    const uint64_t modulus = ciphertext.moduli[tower];
    uint64_t product = 0;
    for (uint32_t secretIndex = 0; secretIndex <= index; ++secretIndex) {
        const uint64_t value = ciphertext.At(1, tower, index - secretIndex);
        const int8_t sign = secret.coefficients[secretIndex];
        if (sign > 0)
            product = AddMod(product, value, modulus);
        else if (sign < 0)
            product = SubtractMod(product, value, modulus);
    }
    for (uint32_t secretIndex = index + 1; secretIndex < ciphertext.ringDimension;
         ++secretIndex) {
        const uint64_t value =
            ciphertext.At(1, tower, ciphertext.ringDimension + index - secretIndex);
        const int8_t sign = secret.coefficients[secretIndex];
        if (sign > 0)
            product = SubtractMod(product, value, modulus);
        else if (sign < 0)
            product = AddMod(product, value, modulus);
    }
    return AddMod(ciphertext.At(0, tower, index), product, modulus);
}

uint64_t BaseModulus(uint32_t bits) {
    if (bits < 2 || bits > 32)
        throw std::invalid_argument("raw CHAM base modulus bits must be in [2,32]");
    return 1ULL << bits;
}

}  // namespace

RawTernarySecretKey MakeDeterministicTernarySecret(uint32_t ringDimension,
                                                   uint64_t seed) {
    if (ringDimension == 0)
        throw std::invalid_argument("raw CHAM secret ring dimension must be nonzero");
    RawTernarySecretKey secret{ringDimension, std::vector<int8_t>(ringDimension)};
    uint64_t state = seed;
    for (auto& coefficient : secret.coefficients)
        coefficient = static_cast<int8_t>(SplitMix64(state) % 3) - 1;
    return secret;
}

RawRnsCiphertext EncodeChamInputQp(const std::vector<uint64_t>& input,
                                   uint32_t baseModulusBits,
                                   const QpToQParameters& parameters) {
    const uint64_t plaintextModulus = BaseModulus(baseModulusBits);
    if (input.empty() || input.size() > parameters.ringDimension)
        throw std::invalid_argument("raw CHAM input length must be in [1,N]");
    const auto moduli = QpModuli(parameters);
    auto encoded = AllocateRawRnsCiphertext(parameters.ringDimension, 1, moduli);
    const __uint128_t bigQ = static_cast<__uint128_t>(parameters.retainedModuli[0]) *
                             parameters.retainedModuli[1];
    for (uint32_t coefficient = 0; coefficient < input.size(); ++coefficient) {
        if (input[coefficient] >= plaintextModulus)
            throw std::invalid_argument("raw CHAM input coefficient exceeds base modulus");
        const __uint128_t scaled =
            (bigQ * input[coefficient] + plaintextModulus / 2) / plaintextModulus;
        for (size_t tower = 0; tower < parameters.retainedModuli.size(); ++tower) {
            const uint64_t modulus = parameters.retainedModuli[tower];
            encoded.At(0, tower, coefficient) = MultiplyMod(
                static_cast<uint64_t>(scaled % modulus), parameters.specialModulus % modulus,
                modulus);
        }
        encoded.At(0, parameters.retainedModuli.size(), coefficient) = 0;
    }
    return encoded;
}

RawRnsCiphertext EncodeChamMatrixRowQp(const std::vector<int64_t>& row,
                                       const QpToQParameters& parameters) {
    if (row.empty() || row.size() > parameters.ringDimension)
        throw std::invalid_argument("raw CHAM row length must be in [1,N]");
    const auto moduli = QpModuli(parameters);
    auto encoded = AllocateRawRnsCiphertext(parameters.ringDimension, 1, moduli);
    for (size_t tower = 0; tower < moduli.size(); ++tower) {
        encoded.At(0, tower, 0) = SignedMod(row[0], moduli[tower]);
        for (uint32_t coefficient = 1; coefficient < row.size(); ++coefficient) {
            if (row[coefficient] == std::numeric_limits<int64_t>::min())
                throw std::invalid_argument("raw CHAM row coefficient magnitude is unsupported");
            encoded.At(0, tower, parameters.ringDimension - coefficient) =
                SignedMod(-row[coefficient], moduli[tower]);
        }
    }
    return encoded;
}

RawRnsCiphertext EncryptRawRlweSymmetric(const RawRnsCiphertext& plaintext,
                                         const RawTernarySecretKey& secret,
                                         uint64_t seed) {
    ValidatePolynomial(plaintext, 1);
    RequireSecret(secret, plaintext.ringDimension);
    auto ciphertext =
        AllocateRawRnsCiphertext(plaintext.ringDimension, 2, plaintext.moduli);
    uint64_t state = seed;
    std::vector<int8_t> error(plaintext.ringDimension);
    for (auto& coefficient : error)
        coefficient = static_cast<int8_t>(SplitMix64(state) % 3) - 1;

    for (size_t tower = 0; tower < plaintext.moduli.size(); ++tower) {
        const uint64_t modulus = plaintext.moduli[tower];
        std::vector<uint64_t> secretPolynomial(secret.ringDimension);
        for (uint32_t coefficient = 0; coefficient < secret.ringDimension; ++coefficient)
            secretPolynomial[coefficient] = SignedMod(secret.coefficients[coefficient], modulus);
        for (uint32_t coefficient = 0; coefficient < plaintext.ringDimension; ++coefficient)
            ciphertext.At(1, tower, coefficient) = SplitMix64(state) % modulus;
        std::vector<uint64_t> uniform(plaintext.ringDimension);
        std::copy_n(&ciphertext.At(1, tower, 0), plaintext.ringDimension, uniform.begin());
        const auto product =
            NegacyclicMultiplyNtt(uniform, secretPolynomial, modulus);
        for (uint32_t coefficient = 0; coefficient < plaintext.ringDimension; ++coefficient) {
            uint64_t phase = AddMod(plaintext.At(0, tower, coefficient),
                                    SignedMod(error[coefficient], modulus), modulus);
            ciphertext.At(0, tower, coefficient) = SubtractMod(phase, product[coefficient], modulus);
        }
    }
    return ciphertext;
}

RawRnsCiphertext MultiplyRawRlweByPlainScalar(const RawRnsCiphertext& ciphertext,
                                              const RawRnsCiphertext& plaintext) {
    ValidatePolynomial(ciphertext, 2);
    ValidatePolynomial(plaintext, 1);
    if (ciphertext.ringDimension != plaintext.ringDimension ||
        ciphertext.moduli != plaintext.moduli)
        throw std::invalid_argument("raw CHAM ciphertext/plaintext parameters mismatch");
    auto output = AllocateRawRnsCiphertext(ciphertext.ringDimension, 2, ciphertext.moduli);
    for (size_t tower = 0; tower < ciphertext.moduli.size(); ++tower) {
        for (uint32_t component = 0; component < 2; ++component) {
            std::vector<uint64_t> ciphertextPolynomial(ciphertext.ringDimension);
            std::vector<uint64_t> plaintextPolynomial(ciphertext.ringDimension);
            std::copy_n(&ciphertext.At(component, tower, 0), ciphertext.ringDimension,
                        ciphertextPolynomial.begin());
            std::copy_n(&plaintext.At(0, tower, 0), ciphertext.ringDimension,
                        plaintextPolynomial.begin());
            const auto product = NegacyclicMultiplyNtt(
                ciphertextPolynomial, plaintextPolynomial, ciphertext.moduli[tower]);
            std::copy(product.begin(), product.end(), &output.At(component, tower, 0));
        }
    }
    return output;
}

RawRnsCiphertext TransformRawRlweInput(const RawRnsCiphertext& ciphertext) {
    ValidatePolynomial(ciphertext, 2);
    auto transformed = AllocateRawRnsCiphertext(ciphertext.ringDimension, 2, ciphertext.moduli);
    for (size_t tower = 0; tower < ciphertext.moduli.size(); ++tower) {
        for (uint32_t component = 0; component < 2; ++component) {
            const auto* first = &ciphertext.At(component, tower, 0);
            const std::vector<uint64_t> input(first, first + ciphertext.ringDimension);
            const auto values = NegacyclicForwardNtt(input, ciphertext.moduli[tower]);
            std::copy(values.begin(), values.end(), &transformed.At(component, tower, 0));
        }
    }
    return transformed;
}

RawRnsCiphertext MultiplyRawRlweByPlainCachedInput(
    const RawRnsCiphertext& ciphertext, const RawRnsCiphertext& plaintext,
    const RawRnsCiphertext& transformedInput) {
    ValidatePolynomial(ciphertext, 2);
    ValidatePolynomial(plaintext, 1);
    ValidatePolynomial(transformedInput, 2);
    if (ciphertext.ringDimension != plaintext.ringDimension ||
        ciphertext.moduli != plaintext.moduli ||
        ciphertext.ringDimension != transformedInput.ringDimension ||
        ciphertext.moduli != transformedInput.moduli)
        throw std::invalid_argument("raw CHAM cached input parameters mismatch");
    auto output = AllocateRawRnsCiphertext(ciphertext.ringDimension, 2, ciphertext.moduli);
    for (size_t tower = 0; tower < ciphertext.moduli.size(); ++tower) {
        for (uint32_t component = 0; component < 2; ++component) {
            const auto* first = &ciphertext.At(component, tower, 0);
            const std::vector<uint64_t> input(first, first + ciphertext.ringDimension);
            first = &plaintext.At(0, tower, 0);
            const std::vector<uint64_t> weight(first, first + ciphertext.ringDimension);
            first = &transformedInput.At(component, tower, 0);
            const std::vector<uint64_t> cached(first, first + ciphertext.ringDimension);
            const auto product = NegacyclicMultiplyNttCachedInput(
                input, weight, ciphertext.moduli[tower], cached);
            std::copy(product.begin(), product.end(), &output.At(component, tower, 0));
        }
    }
    return output;
}

std::vector<uint64_t> SecretKeyRns(const RawTernarySecretKey& secret,
                                   const std::vector<uint64_t>& moduli) {
    RequireSecret(secret, secret.ringDimension);
    if (moduli.empty())
        throw std::invalid_argument("raw CHAM secret RNS basis must be nonempty");
    std::vector<uint64_t> output(static_cast<size_t>(secret.ringDimension) * moduli.size());
    for (size_t tower = 0; tower < moduli.size(); ++tower) {
        for (uint32_t coefficient = 0; coefficient < secret.ringDimension; ++coefficient)
            output[tower * secret.ringDimension + coefficient] =
                SignedMod(secret.coefficients[coefficient], moduli[tower]);
    }
    return output;
}

std::vector<uint64_t> DecryptRawRlweCoefficient(const RawRnsCiphertext& ciphertext,
                                                const RawTernarySecretKey& secret,
                                                uint32_t coefficientIndex) {
    ValidatePolynomial(ciphertext, 2);
    RequireSecret(secret, ciphertext.ringDimension);
    if (coefficientIndex >= ciphertext.ringDimension)
        throw std::out_of_range("raw CHAM decrypt coefficient index exceeds ring dimension");
    std::vector<uint64_t> output(ciphertext.moduli.size());
    for (size_t tower = 0; tower < ciphertext.moduli.size(); ++tower)
        output[tower] = PhaseCoefficient(ciphertext, secret, tower, coefficientIndex);
    return output;
}

uint64_t DecodeChamQResidues(const std::vector<uint64_t>& residues,
                             uint32_t baseModulusBits,
                             const QpToQParameters& parameters) {
    const uint64_t plaintextModulus = BaseModulus(baseModulusBits);
    if (parameters.retainedModuli.size() != 2 || residues.size() != 2)
        throw std::invalid_argument("raw CHAM decode requires exactly two Q residues");
    const uint64_t q0 = parameters.retainedModuli[0];
    const uint64_t q1 = parameters.retainedModuli[1];
    if (residues[0] >= q0 || residues[1] >= q1)
        throw std::invalid_argument("raw CHAM decode received non-canonical residue");
    const uint64_t difference = residues[1] >= residues[0] % q1
                                    ? residues[1] - residues[0] % q1
                                    : q1 - (residues[0] % q1 - residues[1]);
    const uint64_t coefficient = MultiplyMod(difference, InverseMod(q0 % q1, q1), q1);
    const __uint128_t composed = residues[0] + static_cast<__uint128_t>(q0) * coefficient;
    const __uint128_t bigQ = static_cast<__uint128_t>(q0) * q1;
    const __uint128_t decoded =
        (composed * plaintextModulus + (bigQ >> 1)) / bigQ;
    return static_cast<uint64_t>(decoded % plaintextModulus);
}

}  // namespace coefficient_hmvp
