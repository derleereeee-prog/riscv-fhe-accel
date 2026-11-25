#include "raw_ntt_scalar.h"

#include <algorithm>
#include <stdexcept>

#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
#include "raw_ntt_rvv.h"
#endif

namespace coefficient_hmvp {
namespace {

uint64_t MultiplyMod(uint64_t lhs, uint64_t rhs, uint64_t modulus) {
    return static_cast<uint64_t>((static_cast<__uint128_t>(lhs) * rhs) % modulus);
}

uint64_t PowerMod(uint64_t base, uint64_t exponent, uint64_t modulus) {
    uint64_t output = 1;
    while (exponent != 0) {
        if (exponent & 1)
            output = MultiplyMod(output, base, modulus);
        base = MultiplyMod(base, base, modulus);
        exponent >>= 1;
    }
    return output;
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
        throw std::invalid_argument("NTT inverse does not exist");
    oldS %= static_cast<__int128_t>(modulus);
    if (oldS < 0)
        oldS += modulus;
    return static_cast<uint64_t>(oldS);
}

uint64_t FindPrimitive2NRoot(uint32_t ringDimension, uint64_t modulus) {
    const uint64_t order = static_cast<uint64_t>(ringDimension) * 2;
    if ((modulus - 1) % order != 0)
        throw std::invalid_argument("2N does not divide q-1");
    const uint64_t exponent = (modulus - 1) / order;
    for (uint64_t candidate = 2; candidate < 10000; ++candidate) {
        const uint64_t root = PowerMod(candidate, exponent, modulus);
        if (PowerMod(root, ringDimension, modulus) == modulus - 1)
            return root;
    }
    throw std::runtime_error("failed to find primitive 2N-th root");
}

void CyclicNtt(std::vector<uint64_t>& values, uint64_t root, uint64_t modulus,
               bool inverse) {
    const uint32_t count = static_cast<uint32_t>(values.size());
    for (uint32_t i = 1, j = 0; i < count; ++i) {
        uint32_t bit = count >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(values[i], values[j]);
    }

    const uint64_t transformRoot = inverse ? InverseMod(root, modulus) : root;
    for (uint32_t length = 2; length <= count; length <<= 1) {
        const uint64_t stepRoot = PowerMod(transformRoot, count / length, modulus);
        for (uint32_t offset = 0; offset < count; offset += length) {
            uint64_t twiddle = 1;
            for (uint32_t lane = 0; lane < length / 2; ++lane) {
                const uint64_t even = values[offset + lane];
                const uint64_t odd =
                    MultiplyMod(values[offset + lane + length / 2], twiddle, modulus);
                values[offset + lane] = even >= modulus - odd
                                                  ? even - (modulus - odd)
                                                  : even + odd;
                values[offset + lane + length / 2] =
                    even >= odd ? even - odd : modulus - (odd - even);
                twiddle = MultiplyMod(twiddle, stepRoot, modulus);
            }
        }
        if (length == count)
            break;
    }
    if (inverse) {
        const uint64_t countInverse = InverseMod(count, modulus);
        for (uint64_t& value : values)
            value = MultiplyMod(value, countInverse, modulus);
    }
}

#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
void BitReverse(std::vector<uint64_t>& values) {
    const uint32_t count = static_cast<uint32_t>(values.size());
    for (uint32_t i = 1, j = 0; i < count; ++i) {
        uint32_t bit = count >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(values[i], values[j]);
    }
}

std::vector<uint64_t> BitReverseByteOffsets(uint32_t count) {
    std::vector<uint64_t> offsets(count);
    uint32_t reversed = 0;
    for (uint32_t index = 0; index < count; ++index) {
        if (index != 0) {
            uint32_t bit = count >> 1;
            for (; reversed & bit; bit >>= 1)
                reversed ^= bit;
            reversed ^= bit;
        }
        offsets[index] = static_cast<uint64_t>(reversed) * sizeof(uint64_t);
    }
    return offsets;
}

void CyclicNttRvvAfterFirstStage(std::vector<uint64_t>& values, uint64_t root,
                                  uint64_t modulus, bool inverse) {
    const uint32_t count = static_cast<uint32_t>(values.size());
    const uint64_t transformRoot = inverse ? InverseMod(root, modulus) : root;
    std::vector<uint64_t> twiddles(count / 2);
    for (uint32_t length = 4; length <= count; length <<= 1) {
        const uint32_t halfLength = length / 2;
        const uint64_t stepRoot = PowerMod(transformRoot, count / length, modulus);
        twiddles[0] = 1;
        for (uint32_t lane = 1; lane < halfLength; ++lane)
            twiddles[lane] = MultiplyMod(twiddles[lane - 1], stepRoot, modulus);
        coefficient_hmvp_raw_ntt_stage_rvv(
            values.data(), twiddles.data(), count, halfLength, modulus);
        if (length == count)
            break;
    }
    if (inverse)
        coefficient_hmvp_raw_ntt_mul_scalar_rvv(
            values.data(), InverseMod(count, modulus), count, modulus);
}

void CyclicInverseNttRvvF4Accumulate(std::vector<uint64_t>& values, uint64_t root,
                                      uint64_t modulus, bool firstStageReady,
                                      const std::vector<uint64_t>& scaleTwist,
                                      uint64_t* destination) {
    const uint32_t count = static_cast<uint32_t>(values.size());
    if (!firstStageReady)
        BitReverse(values);
    const uint64_t transformRoot = InverseMod(root, modulus);
    std::vector<uint64_t> twiddles(count / 2);
    for (uint32_t length = firstStageReady ? 4 : 2; length <= count; length <<= 1) {
        const uint32_t halfLength = length / 2;
        const uint64_t stepRoot = PowerMod(transformRoot, count / length, modulus);
        twiddles[0] = 1;
        for (uint32_t lane = 1; lane < halfLength; ++lane)
            twiddles[lane] = MultiplyMod(twiddles[lane - 1], stepRoot, modulus);
        if (length == count) {
            coefficient_hmvp_raw_ntt_final_stage_scale_twist_accumulate_rvv(
                values.data(), twiddles.data(), scaleTwist.data(), destination,
                count, modulus);
            return;
        }
        coefficient_hmvp_raw_ntt_stage_rvv(
            values.data(), twiddles.data(), count, halfLength, modulus);
    }
}

void CyclicNttRvv(std::vector<uint64_t>& values, uint64_t root, uint64_t modulus,
                  bool inverse) {
    const uint32_t count = static_cast<uint32_t>(values.size());
    BitReverse(values);

    const uint64_t transformRoot = inverse ? InverseMod(root, modulus) : root;
    std::vector<uint64_t> twiddles(count / 2);
#ifdef COEFFICIENT_HMVP_F1_MATERIALIZED_STAGE
    std::vector<uint64_t> productScratch(count / 2);
#endif
    for (uint32_t length = 2; length <= count; length <<= 1) {
        const uint32_t halfLength = length / 2;
        const uint64_t stepRoot = PowerMod(transformRoot, count / length, modulus);
        twiddles[0] = 1;
        for (uint32_t lane = 1; lane < halfLength; ++lane)
            twiddles[lane] = MultiplyMod(twiddles[lane - 1], stepRoot, modulus);
#ifdef COEFFICIENT_HMVP_F1_MATERIALIZED_STAGE
        coefficient_hmvp_raw_ntt_stage_materialized_rvv(
            values.data(), twiddles.data(), productScratch.data(), count,
            halfLength, modulus);
#else
        coefficient_hmvp_raw_ntt_stage_rvv(
            values.data(), twiddles.data(), count, halfLength, modulus);
#endif
        if (length == count)
            break;
    }
    if (inverse) {
        coefficient_hmvp_raw_ntt_mul_scalar_rvv(
            values.data(), InverseMod(count, modulus), count, modulus);
    }
}
#endif

}  // namespace

static std::vector<uint64_t> NegacyclicMultiplyNttScalarImpl(const std::vector<uint64_t>& lhs,
                                                  const std::vector<uint64_t>& rhs,
                                                  uint64_t modulus, const std::vector<uint64_t>* cachedLhs) {
    if (lhs.empty() || lhs.size() != rhs.size() ||
        (lhs.size() & (lhs.size() - 1)) != 0 || lhs.size() > UINT32_MAX)
        throw std::invalid_argument("NTT operands require one equal nonempty power-of-two size");
    for (const uint64_t value : lhs) {
        if (value >= modulus)
            throw std::invalid_argument("NTT lhs contains non-canonical residue");
    }
    for (const uint64_t value : rhs) {
        if (value >= modulus)
            throw std::invalid_argument("NTT rhs contains non-canonical residue");
    }

    const uint32_t count = static_cast<uint32_t>(lhs.size());
    const uint64_t psi = FindPrimitive2NRoot(count, modulus);
    const uint64_t omega = MultiplyMod(psi, psi, modulus);
    std::vector<uint64_t> lhsTransform(count);
    std::vector<uint64_t> rhsTransform(count);
    uint64_t twist = 1;
    for (uint32_t i = 0; i < count; ++i) {
        if (!cachedLhs) lhsTransform[i] = MultiplyMod(lhs[i], twist, modulus);
        rhsTransform[i] = MultiplyMod(rhs[i], twist, modulus);
        twist = MultiplyMod(twist, psi, modulus);
    }
    if (cachedLhs) lhsTransform = *cachedLhs;
    else CyclicNtt(lhsTransform, omega, modulus, false);
    CyclicNtt(rhsTransform, omega, modulus, false);
    for (uint32_t i = 0; i < count; ++i)
        lhsTransform[i] = MultiplyMod(lhsTransform[i], rhsTransform[i], modulus);
    CyclicNtt(lhsTransform, omega, modulus, true);
    const uint64_t psiInverse = InverseMod(psi, modulus);
    twist = 1;
    for (uint32_t i = 0; i < count; ++i) {
        lhsTransform[i] = MultiplyMod(lhsTransform[i], twist, modulus);
        twist = MultiplyMod(twist, psiInverse, modulus);
    }
    return lhsTransform;
}

static std::vector<uint64_t> NegacyclicMultiplyNttImpl(const std::vector<uint64_t>& lhs,
                                            const std::vector<uint64_t>& rhs,
                                            uint64_t modulus, const std::vector<uint64_t>* cachedLhs) {
#ifndef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
    return NegacyclicMultiplyNttScalarImpl(lhs, rhs, modulus, cachedLhs);
#else
    if (lhs.empty() || lhs.size() != rhs.size() ||
        (lhs.size() & (lhs.size() - 1)) != 0 || lhs.size() > UINT32_MAX)
        throw std::invalid_argument("NTT operands require one equal nonempty power-of-two size");
    for (const uint64_t value : lhs) {
        if (value >= modulus)
            throw std::invalid_argument("NTT lhs contains non-canonical residue");
    }
    for (const uint64_t value : rhs) {
        if (value >= modulus)
            throw std::invalid_argument("NTT rhs contains non-canonical residue");
    }

    const uint32_t count = static_cast<uint32_t>(lhs.size());
    const uint64_t psi = FindPrimitive2NRoot(count, modulus);
    const uint64_t omega = MultiplyMod(psi, psi, modulus);
    std::vector<uint64_t> twist(count);
    twist[0] = 1;
    for (uint32_t i = 1; i < count; ++i)
        twist[i] = MultiplyMod(twist[i - 1], psi, modulus);
    std::vector<uint64_t> lhsTransform(count);
    std::vector<uint64_t> rhsTransform(count);
#if defined(COEFFICIENT_HMVP_F3_POINTWISE_INVERSE_STAGE) || \
    defined(COEFFICIENT_HMVP_F4_TWIST_STAGE)
    const std::vector<uint64_t> bitReverseByteOffsets = BitReverseByteOffsets(count);
#endif
#ifdef COEFFICIENT_HMVP_F4_TWIST_STAGE
    if (!cachedLhs) coefficient_hmvp_raw_ntt_pointwise_bitrev_first_stage_rvv(
        lhs.data(), twist.data(), bitReverseByteOffsets.data(), lhsTransform.data(), count, modulus);
    coefficient_hmvp_raw_ntt_pointwise_bitrev_first_stage_rvv(
        rhs.data(), twist.data(), bitReverseByteOffsets.data(), rhsTransform.data(), count, modulus);
    if (cachedLhs) lhsTransform = *cachedLhs;
    else CyclicNttRvvAfterFirstStage(lhsTransform, omega, modulus, false);
    CyclicNttRvvAfterFirstStage(rhsTransform, omega, modulus, false);
#else
    if (!cachedLhs) coefficient_hmvp_raw_ntt_mul_vectors_rvv(
        lhs.data(), twist.data(), lhsTransform.data(), count, modulus);
    coefficient_hmvp_raw_ntt_mul_vectors_rvv(
        rhs.data(), twist.data(), rhsTransform.data(), count, modulus);
    if (cachedLhs) lhsTransform = *cachedLhs;
    else CyclicNttRvv(lhsTransform, omega, modulus, false);
    CyclicNttRvv(rhsTransform, omega, modulus, false);
#endif
#ifdef COEFFICIENT_HMVP_F3_POINTWISE_INVERSE_STAGE
    coefficient_hmvp_raw_ntt_pointwise_bitrev_first_stage_rvv(
        lhsTransform.data(), rhsTransform.data(), bitReverseByteOffsets.data(), twist.data(),
        count, modulus);
    CyclicNttRvvAfterFirstStage(twist, omega, modulus, true);
    lhsTransform.swap(twist);
#else
    coefficient_hmvp_raw_ntt_mul_vectors_rvv(
        lhsTransform.data(), rhsTransform.data(), lhsTransform.data(), count, modulus);
    CyclicNttRvv(lhsTransform, omega, modulus, true);
#endif
    const uint64_t psiInverse = InverseMod(psi, modulus);
    twist[0] = 1;
    for (uint32_t i = 1; i < count; ++i)
        twist[i] = MultiplyMod(twist[i - 1], psiInverse, modulus);
    coefficient_hmvp_raw_ntt_mul_vectors_rvv(
        lhsTransform.data(), twist.data(), lhsTransform.data(), count, modulus);
    coefficient_hmvp_raw_ntt_rvv_mark_multiply();

#ifdef COEFFICIENT_HMVP_VERIFY_RVV_RAW_NTT
    const std::vector<uint64_t> reference =
        NegacyclicMultiplyNttScalar(lhs, rhs, modulus);
    if (lhsTransform != reference)
        throw std::runtime_error("RVV negacyclic NTT output differs from scalar reference");
#endif
    return lhsTransform;
#endif
}

std::vector<uint64_t> NegacyclicMultiplyNttScalar(const std::vector<uint64_t>& lhs,
                                               const std::vector<uint64_t>& rhs,
                                               uint64_t modulus) {
    return NegacyclicMultiplyNttScalarImpl(lhs, rhs, modulus, nullptr);
}

std::vector<uint64_t> NegacyclicMultiplyNtt(const std::vector<uint64_t>& lhs,
                                         const std::vector<uint64_t>& rhs,
                                         uint64_t modulus) {
    return NegacyclicMultiplyNttImpl(lhs, rhs, modulus, nullptr);
}

std::vector<uint64_t> NegacyclicForwardNtt(const std::vector<uint64_t>& input,
                                        uint64_t modulus) {
    if (input.empty() || (input.size() & (input.size() - 1)) != 0 ||
        input.size() > UINT32_MAX || modulus < 3)
        throw std::invalid_argument("cached NTT requires a valid power-of-two polynomial");
    for (uint64_t value : input)
        if (value >= modulus)
            throw std::invalid_argument("cached NTT input contains non-canonical residue");
    const uint32_t count = static_cast<uint32_t>(input.size());
    const uint64_t psi = FindPrimitive2NRoot(count, modulus);
    const uint64_t omega = MultiplyMod(psi, psi, modulus);
    std::vector<uint64_t> result(count);
    std::vector<uint64_t> twist(count);
    twist[0] = 1;
    for (uint32_t i = 1; i < count; ++i)
        twist[i] = MultiplyMod(twist[i - 1], psi, modulus);
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
#ifdef COEFFICIENT_HMVP_F4_TWIST_STAGE
    const auto offsets = BitReverseByteOffsets(count);
    coefficient_hmvp_raw_ntt_pointwise_bitrev_first_stage_rvv(
        input.data(), twist.data(), offsets.data(), result.data(), count, modulus);
    CyclicNttRvvAfterFirstStage(result, omega, modulus, false);
#else
    coefficient_hmvp_raw_ntt_mul_vectors_rvv(
        input.data(), twist.data(), result.data(), count, modulus);
    CyclicNttRvv(result, omega, modulus, false);
#endif
#else
    for (uint32_t i = 0; i < count; ++i)
        result[i] = MultiplyMod(input[i], twist[i], modulus);
    CyclicNtt(result, omega, modulus, false);
#endif
    return result;
}

std::vector<uint64_t> NegacyclicMultiplyNttCachedInput(
    const std::vector<uint64_t>& lhs, const std::vector<uint64_t>& rhs,
    uint64_t modulus, const std::vector<uint64_t>& cachedLhs) {
    if (cachedLhs.size() != lhs.size())
        throw std::invalid_argument("cached NTT dimension mismatch");
    // Caller owns the cache and binds it to this unchanged lhs and modulus.
    // The RVV verification build still compares against the original lhs.
    return NegacyclicMultiplyNttImpl(lhs, rhs, modulus, &cachedLhs);
}

std::vector<uint64_t> NttPointwiseProduct(const std::vector<uint64_t>& lhs,
    const std::vector<uint64_t>& rhs, uint64_t modulus) {
    if (lhs.empty() || lhs.size() != rhs.size() || (lhs.size() & (lhs.size()-1)) ||
        lhs.size() > UINT32_MAX || modulus < 3)
        throw std::invalid_argument("NTT product shape");
    for (size_t i=0;i<lhs.size();++i)
        if (lhs[i]>=modulus || rhs[i]>=modulus) throw std::invalid_argument("NTT product residue");
    std::vector<uint64_t> result(lhs.size());
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
    coefficient_hmvp_raw_ntt_mul_vectors_rvv(lhs.data(),rhs.data(),result.data(),lhs.size(),modulus);
    coefficient_hmvp_raw_ntt_rvv_mark_multiply();
#else
    for (size_t i=0;i<lhs.size();++i) result[i]=MultiplyMod(lhs[i],rhs[i],modulus);
#endif
    return result;
}

std::vector<uint64_t> NegacyclicInverseNtt(const std::vector<uint64_t>& input,
    uint64_t modulus) {
    if (input.empty() || (input.size() & (input.size()-1)) || input.size()>UINT32_MAX || modulus<3)
        throw std::invalid_argument("inverse NTT shape");
    for (auto v:input) if (v>=modulus) throw std::invalid_argument("inverse NTT residue");
    auto result=input;
    const uint32_t count=input.size();
    const auto psi=FindPrimitive2NRoot(count,modulus);
    const auto omega=MultiplyMod(psi,psi,modulus);
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
    CyclicNttRvv(result,omega,modulus,true);
#else
    CyclicNtt(result,omega,modulus,true);
#endif
    std::vector<uint64_t> twist(count); twist[0]=1;
    const auto inverse=InverseMod(psi,modulus);
    for (uint32_t i=1;i<count;++i) twist[i]=MultiplyMod(twist[i-1],inverse,modulus);
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
    coefficient_hmvp_raw_ntt_mul_vectors_rvv(result.data(),twist.data(),result.data(),count,modulus);
#else
    for (uint32_t i=0;i<count;++i) result[i]=MultiplyMod(result[i],twist[i],modulus);
#endif
    return result;
}

void NegacyclicMultiplyNttAccumulate(const std::vector<uint64_t>& lhs,
                                     const std::vector<uint64_t>& rhs,
                                     uint64_t* destination, size_t destinationCount,
                                     uint64_t modulus) {
    if (destination == nullptr || destinationCount != lhs.size() ||
        lhs.empty() || lhs.size() != rhs.size() ||
        (lhs.size() & (lhs.size() - 1)) != 0 || lhs.size() > UINT32_MAX)
        throw std::invalid_argument("NTT accumulate operands require equal nonempty power-of-two size");
    if (destination == lhs.data() || destination == rhs.data())
        throw std::invalid_argument("NTT accumulate destination must not alias operands");
    for (const uint64_t value : lhs) {
        if (value >= modulus)
            throw std::invalid_argument("NTT accumulate lhs contains non-canonical residue");
    }
    for (const uint64_t value : rhs) {
        if (value >= modulus)
            throw std::invalid_argument("NTT accumulate rhs contains non-canonical residue");
    }
    for (size_t i = 0; i < destinationCount; ++i) {
        if (destination[i] >= modulus)
            throw std::invalid_argument("NTT accumulate destination contains non-canonical residue");
    }

    const uint32_t count = static_cast<uint32_t>(lhs.size());
    const uint64_t psi = FindPrimitive2NRoot(count, modulus);
    const uint64_t omega = MultiplyMod(psi, psi, modulus);
    std::vector<uint64_t> lhsTransform(count);
    std::vector<uint64_t> rhsTransform(count);
    std::vector<uint64_t>* inverseTransform = &lhsTransform;
    uint64_t twist = 1;
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
    std::vector<uint64_t> twistVector(count);
    twistVector[0] = 1;
    for (uint32_t i = 1; i < count; ++i)
        twistVector[i] = MultiplyMod(twistVector[i - 1], psi, modulus);
#if defined(COEFFICIENT_HMVP_F3_POINTWISE_INVERSE_STAGE) || \
    defined(COEFFICIENT_HMVP_F4_TWIST_STAGE)
    const std::vector<uint64_t> bitReverseByteOffsets = BitReverseByteOffsets(count);
#endif
#ifdef COEFFICIENT_HMVP_F4_TWIST_STAGE
    coefficient_hmvp_raw_ntt_pointwise_bitrev_first_stage_rvv(
        lhs.data(), twistVector.data(), bitReverseByteOffsets.data(), lhsTransform.data(),
        count, modulus);
    coefficient_hmvp_raw_ntt_pointwise_bitrev_first_stage_rvv(
        rhs.data(), twistVector.data(), bitReverseByteOffsets.data(), rhsTransform.data(),
        count, modulus);
    CyclicNttRvvAfterFirstStage(lhsTransform, omega, modulus, false);
    CyclicNttRvvAfterFirstStage(rhsTransform, omega, modulus, false);
#else
    coefficient_hmvp_raw_ntt_mul_vectors_rvv(lhs.data(), twistVector.data(),
                                              lhsTransform.data(), count, modulus);
    coefficient_hmvp_raw_ntt_mul_vectors_rvv(rhs.data(), twistVector.data(),
                                              rhsTransform.data(), count, modulus);
    CyclicNttRvv(lhsTransform, omega, modulus, false);
    CyclicNttRvv(rhsTransform, omega, modulus, false);
#endif
#ifdef COEFFICIENT_HMVP_F3_POINTWISE_INVERSE_STAGE
    coefficient_hmvp_raw_ntt_pointwise_bitrev_first_stage_rvv(
        lhsTransform.data(), rhsTransform.data(), bitReverseByteOffsets.data(), twistVector.data(),
        count, modulus);
    inverseTransform = &twistVector;
#else
    coefficient_hmvp_raw_ntt_mul_vectors_rvv(lhsTransform.data(), rhsTransform.data(),
                                              lhsTransform.data(), count, modulus);
#endif
    const uint64_t psiInverse = InverseMod(psi, modulus);
#ifdef COEFFICIENT_HMVP_F4_TWIST_STAGE
    const uint64_t countInverse = InverseMod(count, modulus);
    uint64_t scaleTwist = countInverse;
    for (uint32_t i = 0; i < count; ++i) {
        rhsTransform[i] = scaleTwist;
        scaleTwist = MultiplyMod(scaleTwist, psiInverse, modulus);
    }
    CyclicInverseNttRvvF4Accumulate(*inverseTransform, omega, modulus,
#ifdef COEFFICIENT_HMVP_F3_POINTWISE_INVERSE_STAGE
                                    true,
#else
                                    false,
#endif
                                    rhsTransform, destination);
    coefficient_hmvp_raw_ntt_rvv_mark_multiply();
#else
#ifdef COEFFICIENT_HMVP_F3_POINTWISE_INVERSE_STAGE
    CyclicNttRvvAfterFirstStage(*inverseTransform, omega, modulus, true);
#else
    CyclicNttRvv(*inverseTransform, omega, modulus, true);
#endif
    rhsTransform[0] = 1;
    for (uint32_t i = 1; i < count; ++i)
        rhsTransform[i] = MultiplyMod(rhsTransform[i - 1], psiInverse, modulus);
    coefficient_hmvp_raw_ntt_mul_vectors_rvv(inverseTransform->data(), rhsTransform.data(),
                                              inverseTransform->data(), count, modulus);
    coefficient_hmvp_raw_ntt_rvv_mark_multiply();
#endif
#else
    for (uint32_t i = 0; i < count; ++i) {
        lhsTransform[i] = MultiplyMod(lhs[i], twist, modulus);
        rhsTransform[i] = MultiplyMod(rhs[i], twist, modulus);
        twist = MultiplyMod(twist, psi, modulus);
    }
    CyclicNtt(lhsTransform, omega, modulus, false);
    CyclicNtt(rhsTransform, omega, modulus, false);
    for (uint32_t i = 0; i < count; ++i)
        lhsTransform[i] = MultiplyMod(lhsTransform[i], rhsTransform[i], modulus);
    CyclicNtt(lhsTransform, omega, modulus, true);
    const uint64_t psiInverse = InverseMod(psi, modulus);
    twist = 1;
    for (uint32_t i = 0; i < count; ++i) {
        lhsTransform[i] = MultiplyMod(lhsTransform[i], twist, modulus);
        twist = MultiplyMod(twist, psiInverse, modulus);
    }
    inverseTransform = &lhsTransform;
#endif
#ifndef COEFFICIENT_HMVP_F4_TWIST_STAGE
    for (uint32_t i = 0; i < count; ++i) {
        const uint64_t addend = (*inverseTransform)[i];
        destination[i] = destination[i] >= modulus - addend
                             ? destination[i] - (modulus - addend)
                             : destination[i] + addend;
    }
#endif
}

const char* RawNttBackendName() {
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
    return "rvv";
#else
    return "scalar";
#endif
}

uint64_t RawNttRvvCalls() {
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
    return coefficient_hmvp_raw_ntt_rvv_calls();
#else
    return 0;
#endif
}

}  // namespace coefficient_hmvp
