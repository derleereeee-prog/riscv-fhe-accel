#include "public_cham.h"
#ifdef PUBLIC_CHAM_RANGE_REDUCTION
#include "public_cham_range_reduction.h"
#endif
#ifdef COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT
#include "public_cham_wavefront_rvv.h"
#endif
#ifdef COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN
#include "public_cham_inverse_moddown_rvv.h"
#endif
#include "public_cham_mac_rvv.h"
#ifdef PUBLIC_CHAM_KERNEL_H4
#include "public_cham_kernel4_adapter.h"
#endif
#ifdef PUBLIC_CHAM_KERNEL_PRIV
#include "public_cham_kernel4_adapter.h"
#endif
#include "raw_coefficient_adapter.h"
#include "raw_ntt_scalar.h"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <exception>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_QP_TO_Q
#include "raw_qp_rescale_rvv.h"
#endif
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
#include "public_cham_ntt_f1.h"
#include "raw_ntt_rvv.h"
#endif
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_PACKING
#include "raw_packing_rvv.h"
#endif
namespace coefficient_hmvp {
namespace {
uint64_t add(uint64_t a, uint64_t b, uint64_t q) { return a >= q - b ? a - (q - b) : a + b; }
uint64_t sub(uint64_t a, uint64_t b, uint64_t q) { return a >= b ? a - b : q - (b - a); }
uint64_t mul(uint64_t a, uint64_t b, uint64_t q) { return (static_cast<__uint128_t>(a) * b) % q; }
uint64_t powmod(uint64_t a, uint64_t b, uint64_t q) {
    uint64_t x = 1;
    for (; b; b >>= 1, a = mul(a, a, q))
        if (b & 1)
            x = mul(x, a, q);
    return x;
}
// Setup-only tables correspond to the SDK SEALContext/FPGA twiddle ROM.
PublicChamNttPlan MakeNttPlan(uint32_t n, uint64_t q) {
    if (!n || (n & (n - 1)) || (q - 1) % (2 * n))
        throw std::invalid_argument("public NTT plan identity");
    uint64_t root = 0;
    for (uint64_t candidate = 2; !root; ++candidate) {
        uint64_t v = powmod(candidate, (q - 1) / (2 * n), q);
        if (powmod(v, n, q) == q - 1)
            root = v;
    }
    PublicChamNttPlan plan;
    plan.ringDimension = n;
    plan.modulus = q;
    plan.twist.resize(n);
    plan.inverseTwistAndN.resize(n);
    const uint64_t inverseRoot = powmod(root, q - 2, q), inverseN = powmod(n, q - 2, q);
    plan.inverseN = inverseN;
    uint64_t a = 1, b = inverseN;
    for (uint32_t i = 0; i < n; ++i) {
        plan.twist[i] = a;
        plan.inverseTwistAndN[i] = b;
        a = mul(a, root, q);
        b = mul(b, inverseRoot, q);
    }
    for (uint32_t len = 2; len <= n; len *= 2) {
        uint64_t step = powmod(mul(root, root, q), n / len, q),
                 inverseStep = powmod(step, q - 2, q);
        std::vector<uint64_t> fw(len / 2), iv(len / 2);
        a = b = 1;
        for (uint32_t i = 0; i < len / 2; ++i) {
            fw[i] = a;
            iv[i] = b;
            a = mul(a, step, q);
            b = mul(b, inverseStep, q);
        }
        plan.forwardTwiddles.push_back(std::move(fw));
        plan.inverseTwiddles.push_back(std::move(iv));
    }
#ifdef PUBLIC_CHAM_KERNEL_H4
    if (n != 256 && n != 4096) throw std::invalid_argument("H4 migration admits N256/N4096");
    uint32_t logN = 0;
    for (uint32_t x = n; x > 1; x >>= 1) ++logN;
    plan.h4Forward.resize(n); plan.h4ForwardPrecon.resize(n);
    plan.h4Inverse.resize(n); plan.h4InversePrecon.resize(n);
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t reversed = 0;
        for (uint32_t x = i, bit = 0; bit < logN; ++bit, x >>= 1)
            reversed = (reversed << 1) | (x & 1);
        auto fw = plan.twist[i], iv = mul(plan.inverseTwistAndN[i], n, q);
        plan.h4Forward[reversed] = fw;
        plan.h4Inverse[reversed] = iv;
        plan.h4ForwardPrecon[reversed] = (static_cast<__uint128_t>(fw) << 64) / q;
        plan.h4InversePrecon[reversed] = (static_cast<__uint128_t>(iv) << 64) / q;
    }
#endif
    return plan;
}
std::vector<uint64_t> Transform(const std::vector<uint64_t> &input, const PublicChamNttPlan &plan,
                                bool inverse = false, bool stopBeforeLast = false) {
    if (input.size() != plan.ringDimension)
        throw std::invalid_argument("transform/plan shape");
#ifdef PUBLIC_CHAM_KERNEL_H4
    if (stopBeforeLast) throw std::invalid_argument("H4 partial transform unsupported");
    std::vector<uint64_t> h4Output(input.size());
    public_cham_h4_transform(input.data(), h4Output.data(), plan.ringDimension, plan.modulus,
                            inverse ? plan.h4Inverse.data() : plan.h4Forward.data(),
                            inverse ? plan.h4InversePrecon.data() : plan.h4ForwardPrecon.data(),
                            plan.inverseN, inverse);
    return h4Output;
#endif
    const bool fusedEntry = (plan.endpointMask & (inverse ? 1 : 2)) && input.size() > 1 &&
                            !(stopBeforeLast && input.size() == 2) &&
                            !(inverse && (plan.endpointMask & 4) && input.size() == 2);
    const bool fusedExit = inverse && (plan.endpointMask & 4) && input.size() > 1;
    std::vector<uint64_t> data;
    if (fusedEntry) {
        data.resize(input.size());
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
        public_cham_ntt_first_rvv(input.data(), data.data(), plan.bitReverseBytes.data(),
                                  inverse ? nullptr : plan.twist.data(), data.size(), plan.modulus);
#else
        for (size_t i = 0; i < data.size(); i += 2) {
            auto ia = plan.bitReverseBytes[i] / 8, ib = plan.bitReverseBytes[i + 1] / 8;
            auto a = inverse ? input[ia] : mul(input[ia], plan.twist[ia], plan.modulus);
            auto b = inverse ? input[ib] : mul(input[ib], plan.twist[ib], plan.modulus);
            data[i] = add(a, b, plan.modulus); data[i + 1] = sub(a, b, plan.modulus);
        }
#endif
    } else {
        data = inverse ? input : NttPointwiseProduct(input, plan.twist, plan.modulus);
        for (uint32_t i = 1, j = 0; i < plan.ringDimension; ++i) {
            uint32_t bit = plan.ringDimension >> 1;
            for (; j & bit; bit >>= 1)
                j ^= bit;
            j ^= bit;
            if (i < j)
                std::swap(data[i], data[j]);
        }
    }
    const auto &stages = inverse ? plan.inverseTwiddles : plan.forwardTwiddles;
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
    std::vector<uint64_t> scratch(plan.fusedButterfly ? 0 : plan.ringDimension / 2);
#endif
    for (size_t stage = fusedEntry ? 1 : 0; stage < stages.size() - (stopBeforeLast ? 1 : 0); ++stage) {
        const auto &twiddle = stages[stage];
        const bool scaledLast = fusedExit && stage + 1 == stages.size();
        const size_t half = twiddle.size();
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
        if (scaledLast)
            public_cham_ntt_last_scaled_rvv(data.data(), twiddle.data(), plan.inverseTwistAndN.data(), data.size(), plan.modulus);
        else if (plan.fusedButterfly)
            public_cham_ntt_stage_fused_rvv(data.data(), twiddle.data(), data.size(), half,
                                            plan.modulus);
        else
            public_cham_ntt_stage_materialized_rvv(data.data(), twiddle.data(), scratch.data(),
                                                   data.size(), half, plan.modulus);
#else
        for (size_t first = 0; first < data.size(); first += 2 * half)
            for (size_t j = 0; j < half; ++j) {
                uint64_t a = data[first + j],
                         b = mul(data[first + j + half], twiddle[j], plan.modulus);
                auto sum = add(a, b, plan.modulus), diff = sub(a, b, plan.modulus);
                data[first + j] = scaledLast ? mul(sum, plan.inverseTwistAndN[first + j], plan.modulus) : sum;
                data[first + j + half] = scaledLast ? mul(diff, plan.inverseTwistAndN[first + j + half], plan.modulus) : diff;
            }
#endif
    }
    return inverse && !fusedExit && !stopBeforeLast
               ? NttPointwiseProduct(data, plan.inverseTwistAndN, plan.modulus)
               : data;
}
// Public VPU constants are prepared once. Correctness observers run after timing.
RawRnsCiphertext ModDown(const RawRnsCiphertext &input, const QpToQParameters &p,
                         const std::vector<PublicChamNttPlan> &plans) {
    auto output = AllocateRawRnsCiphertext(p.ringDimension, 2, p.retainedModuli);
    for (size_t t = 0; t < 2; ++t) {
        const auto q = p.retainedModuli[t];
        for (uint32_t c = 0; c < 2; ++c) {
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_QP_TO_Q
            coefficient_hmvp_raw_qp_to_q_rvv(&input.At(c, t, 0), &input.At(c, 2, 0),
                                             &output.At(c, t, 0), p.ringDimension, q,
                                             p.specialModulus, plans[t].inverseP);
#else
            for (uint32_t i = 0; i < p.ringDimension; ++i) {
                auto r = input.At(c, 2, i);
                auto centered =
                    r <= p.specialModulus / 2 ? r % q : sub(0, (p.specialModulus - r) % q, q);
                output.At(c, t, i) = mul(sub(input.At(c, t, i), centered, q), plans[t].inverseP, q);
            }
#endif
        }
    }
    return output;
}
uint64_t ticks() {
#ifdef __riscv
    uint64_t x;
    asm volatile("rdcycle %0" : "=r"(x));
    return x;
#else
    return std::chrono::steady_clock::now().time_since_epoch().count();
#endif
}
uint32_t ceil2(uint32_t n) {
    uint32_t x = 1;
    while (x < n)
        x <<= 1;
    return x;
}
std::vector<uint64_t> poly(const RawRnsCiphertext &c, uint32_t comp, size_t t) {
    const auto *x = &c.At(comp, t, 0);
    return {x, x + c.ringDimension};
}
void put(RawRnsCiphertext &c, uint32_t comp, size_t t, const std::vector<uint64_t> &v) {
    std::copy(v.begin(), v.end(), &c.At(comp, t, 0));
}
RawRnsCiphertext combine(RawRnsCiphertext a, const RawRnsCiphertext &b, bool minus = false) {
    if (a.moduli != b.moduli || a.ringDimension != b.ringDimension ||
        a.componentCount != b.componentCount)
        throw std::invalid_argument("combine identity");
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_PACKING
    for (uint32_t c = 0; c < a.componentCount; ++c)
        for (size_t t = 0; t < a.moduli.size(); ++t)
            coefficient_hmvp_raw_add_sub_rvv(&a.At(c, t, 0), &b.At(c, t, 0), &a.At(c, t, 0),
                                             a.ringDimension, a.moduli[t], minus);
#else
    for (uint32_t c = 0; c < a.componentCount; c++)
        for (size_t t = 0; t < a.moduli.size(); t++)
            for (uint32_t i = 0; i < a.ringDimension; i++)
                a.At(c, t, i) = minus ? sub(a.At(c, t, i), b.At(c, t, i), a.moduli[t])
                                      : add(a.At(c, t, i), b.At(c, t, i), a.moduli[t]);
#endif
    return a;
}
RawRnsCiphertext mono(const RawRnsCiphertext &a, uint32_t shift) {
    auto b = AllocateRawRnsCiphertext(a.ringDimension, 2, a.moduli);
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_PACKING
    for (uint32_t c = 0; c < 2; ++c)
        for (size_t t = 0; t < a.moduli.size(); ++t)
            coefficient_hmvp_raw_monomial_rvv(&a.At(c, t, 0), &b.At(c, t, 0), a.ringDimension,
                                              shift, a.moduli[t]);
#else
    for (uint32_t c = 0; c < 2; c++)
        for (size_t t = 0; t < a.moduli.size(); t++)
            for (uint32_t i = 0; i < a.ringDimension; i++) {
                auto j = i + shift;
                auto v = a.At(c, t, i);
                b.At(c, t, j % a.ringDimension) = j >= a.ringDimension && v ? a.moduli[t] - v : v;
            }
#endif
    return b;
}
RawRnsCiphertext automorph(const RawRnsCiphertext &a, uint32_t g) {
    auto b = AllocateRawRnsCiphertext(a.ringDimension, 2, a.moduli);
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_PACKING
    const uint32_t mask = 2 * a.ringDimension - 1;
    uint32_t inverse = 1;
    while ((uint64_t(inverse) * g & mask) != 1)
        inverse += 2;
    for (uint32_t c = 0; c < 2; ++c)
        for (size_t t = 0; t < a.moduli.size(); ++t)
#ifdef PUBLIC_CHAM_KERNEL_PRIV
            public_cham_coeff_priv(&a.At(c, t, 0), &b.At(c, t, 0), a.ringDimension,
                                   inverse, a.moduli[t]);
#else
            coefficient_hmvp_raw_automorphism_rvv(&a.At(c, t, 0), &b.At(c, t, 0), a.ringDimension,
                                               inverse, a.moduli[t]);
#endif
#else
    for (uint32_t c = 0; c < 2; c++)
        for (size_t t = 0; t < a.moduli.size(); t++)
            for (uint32_t i = 0; i < a.ringDimension; i++) {
                auto j = (uint64_t(i) * g) % (2 * a.ringDimension);
                auto v = a.At(c, t, i);
                b.At(c, t, j % a.ringDimension) = j >= a.ringDimension && v ? a.moduli[t] - v : v;
            }
#endif
    return b;
}
void accumulate(std::vector<uint64_t> &sum, const std::vector<uint64_t> &v, uint64_t q) {
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_PACKING
    coefficient_hmvp_raw_accumulate_rvv(sum.data(), v.data(), sum.size(), q);
#else
    for (size_t i = 0; i < sum.size(); ++i)
        sum[i] = add(sum[i], v[i], q);
#endif
}
void DirectProductAccumulate(uint64_t *destination, const uint64_t *lhs, const uint64_t *rhs,
                             uint32_t n, uint64_t q) {
#if defined(COEFFICIENT_HMVP_USE_RVV_RAW_NTT) && defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_F2)
    public_cham_mac_rvv(destination, lhs, rhs, n, q);
#else
    for (uint32_t i = 0; i < n; ++i)
        destination[i] = add(destination[i], mul(lhs[i], rhs[i], q), q);
#endif
}
uint64_t read64(std::istream &s) {
    uint64_t x = 0;
    for (unsigned i = 0; i < 8; i++) {
        int b = s.get();
        if (b < 0)
            throw std::runtime_error("truncated public fixture");
        x |= uint64_t(b) << 8 * i;
    }
    return x;
}
RawRnsCiphertext readct(std::istream &s, uint32_t n, uint32_t comps,
                        const std::vector<uint64_t> &qs) {
    auto c = AllocateRawRnsCiphertext(n, comps, qs);
    for (auto &x : c.coefficients)
        x = read64(s);
    for (size_t t = 0; t < qs.size(); t++)
        for (uint32_t k = 0; k < comps; k++)
            for (uint32_t i = 0; i < n; i++)
                if (c.At(k, t, i) >= qs[t])
                    throw std::runtime_error("noncanonical fixture");
    return c;
}
} // namespace
PublicChamFixture ReadPublicChamFixture(const std::string &path) {
    std::ifstream s(path, std::ios::binary);
    if (!s)
        throw std::runtime_error("fixture open failed");
    char magic[8];
    s.read(magic, 8);
    if (std::string(magic, 8) != "CHAMPUB1")
        throw std::runtime_error("fixture magic");
    PublicChamFixture f;
    auto &p = f.parameters;
    p.ringDimension = read64(s);
    f.rows = read64(s);
    f.columns = read64(s);
    f.subRows = read64(s);
    f.subColumns = read64(s);
    f.baseBits = read64(s);
    p.retainedModuli = {read64(s), read64(s)};
    p.specialModulus = read64(s);
    uint64_t ni = read64(s), nw = read64(s), nk = read64(s);
    if (!p.ringDimension || p.ringDimension > 4096 || (p.ringDimension & (p.ringDimension - 1)) ||
        !f.rows || f.rows > p.ringDimension || !f.columns || !f.subRows || !f.subColumns ||
        ni == 0 || ni > 4 || nw > 4 * p.ringDimension || nk > 12)
        throw std::runtime_error("fixture shape bounds");
    const auto official = ChamV12QpParameters();
    const uint32_t padded = ceil2(f.rows);
    uint32_t expectedSubRows =
        std::min(padded, uint32_t(1) << (31 - __builtin_clz(p.ringDimension /
                                                            std::min(p.ringDimension, f.columns))));
    expectedSubRows = std::max(1u, expectedSubRows / 2);
    const uint32_t expectedSubColumns = p.ringDimension / expectedSubRows;
    uint32_t keyCount = 0;
    for (uint32_t x = p.ringDimension; x > 1; x >>= 1)
        ++keyCount;
    if (p.retainedModuli != official.retainedModuli ||
        p.specialModulus != official.specialModulus || f.baseBits != 20 ||
        f.subRows != expectedSubRows || f.subColumns != expectedSubColumns ||
        ni != (uint64_t(f.columns) + f.subColumns - 1) / f.subColumns ||
        nw != uint64_t(padded / f.subRows) * ni || nk != keyCount)
        throw std::runtime_error("fixture public CHAM contract mismatch");
    f.secret.ringDimension = p.ringDimension;
    for (uint32_t i = 0; i < p.ringDimension; i++) {
        auto v = read64(s);
        if (v > 2)
            throw std::runtime_error("secret fixture");
        f.secret.coefficients.push_back(int8_t(v) - 1);
    }
    auto qp = p.retainedModuli;
    qp.push_back(p.specialModulus);
    for (uint64_t i = 0; i < ni; i++)
        f.inputs.push_back(readct(s, p.ringDimension, 2, qp));
    for (uint64_t i = 0; i < nw; i++)
        f.weights.push_back(readct(s, p.ringDimension, 1, qp));
    for (uint64_t i = 0; i < nw * f.subRows; i++)
        f.weightRowMap.push_back(read64(s));
    for (uint64_t i = 0; i < nk; i++) {
        PublicChamKey k;
        k.index = read64(s);
        if (!(k.index & 1) || k.index >= 2 * p.ringDimension)
            throw std::runtime_error("key index");
        for (unsigned j = 0; j < 2; j++)
            k.terms.push_back(readct(s, p.ringDimension, 2, qp));
        f.keys.push_back(std::move(k));
    }
    std::vector<bool> rowsSeen(padded, false), keysSeen(keyCount, false);
    for (uint64_t b = 0; b < nw / ni; ++b) {
        for (uint32_t r = 0; r < f.subRows; ++r) {
            uint32_t row = f.weightRowMap[b * ni * f.subRows + r];
            if (row >= padded || rowsSeen[row])
                throw std::runtime_error("fixture repeated/out-of-range row map");
            rowsSeen[row] = true;
            for (uint64_t j = 1; j < ni; ++j)
                if (f.weightRowMap[(b * ni + j) * f.subRows + r] != row)
                    throw std::runtime_error("fixture inconsistent column row map");
        }
    }
    for (const auto &key : f.keys) {
        uint32_t g = key.index - 1, level = 0;
        if (g < 2 || (g & (g - 1)))
            throw std::runtime_error("fixture unsupported Galois key");
        for (uint32_t v = g; v > 2; v >>= 1)
            ++level;
        if (level >= keyCount || keysSeen[level])
            throw std::runtime_error("fixture duplicate Galois key");
        keysSeen[level] = true;
    }
    f.reference = readct(s, p.ringDimension, 2, p.retainedModuli);
    for (uint32_t i = 0; i < f.rows; i++)
        f.expected.push_back(read64(s));
    if (s.peek() != EOF)
        throw std::runtime_error("fixture trailing bytes");
    return f;
}
PublicChamPrepared PreparePublicCham(const PublicChamFixture &f, bool fusedButterfly,
                                     bool fusedPointwiseAccumulation, unsigned endpointMask,
                                     unsigned wavefrontMode, unsigned inverseModdownMode,
                                     unsigned packingScheduleMode) {
#ifdef PUBLIC_CHAM_RANGE_REDUCTION
    if (wavefrontMode || inverseModdownMode || packingScheduleMode)
        throw std::invalid_argument("range reduction candidate admits serial combined control only");
#endif
    if (endpointMask > 7) throw std::invalid_argument("endpoint mask");
#if defined(COEFFICIENT_HMVP_USE_RVV_RAW_NTT) && !defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_F2)
    if (fusedPointwiseAccumulation)
        throw std::invalid_argument("public F2 build support required");
#endif
    if (wavefrontMode > 3 || (wavefrontMode && (!fusedPointwiseAccumulation || f.parameters.ringDimension < 2)))
        throw std::invalid_argument("wavefront requires direct F2 and N>=2");
    if (inverseModdownMode > 3 || (inverseModdownMode && f.parameters.ringDimension < 2))
        throw std::invalid_argument("inverse/moddown mode requires N>=2");
    if (packingScheduleMode > 11)
        throw std::invalid_argument("packing schedule mode");
    if (packingScheduleMode >= 2 &&
        (!fusedPointwiseAccumulation || wavefrontMode != 3 || inverseModdownMode != 2))
        throw std::invalid_argument("packing sibling pair requires direct F2, wavefront 3, inverse/moddown 2");
#if !defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT) || !defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN)
    if (packingScheduleMode >= 2)
        throw std::invalid_argument("packing sibling pair build support required");
#endif
#if defined(COEFFICIENT_HMVP_USE_RVV_RAW_NTT) && !defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT)
    if (wavefrontMode) throw std::invalid_argument("wavefront build support required");
#endif
#if defined(COEFFICIENT_HMVP_USE_RVV_RAW_NTT) && !defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN)
    if (inverseModdownMode) throw std::invalid_argument("inverse/moddown build support required");
#endif
    PublicChamPrepared p{f, f.keys, {}, fusedPointwiseAccumulation, wavefrontMode,
                         inverseModdownMode, packingScheduleMode};
    auto moduli = f.parameters.retainedModuli;
    moduli.push_back(f.parameters.specialModulus);
    for (auto q : moduli) {
        auto plan = MakeNttPlan(f.parameters.ringDimension, q);
        plan.fusedButterfly = fusedButterfly;
        plan.endpointMask = endpointMask;
        if (endpointMask & 3) {
            plan.bitReverseBytes.resize(plan.ringDimension);
            for (uint32_t i = 0; i < plan.ringDimension; ++i) {
                uint32_t reverse = 0, value = i;
                for (uint32_t n = plan.ringDimension; n > 1; n >>= 1) {
                    reverse = (reverse << 1) | (value & 1); value >>= 1;
                }
                plan.bitReverseBytes[i] = uint64_t(reverse) * sizeof(uint64_t);
            }
        }
        if (q != f.parameters.specialModulus)
            plan.inverseP = powmod(f.parameters.specialModulus % q, q - 2, q);
        p.nttPlans.push_back(std::move(plan));
    }
    for (auto &k : p.nttKeys)
        for (auto &term : k.terms)
            for (size_t t = 0; t < term.moduli.size(); t++)
                for (uint32_t c = 0; c < 2; c++)
                    put(term, c, t, Transform(poly(term, c, t), p.nttPlans[t]));
#ifdef PUBLIC_CHAM_ALLOPT
    if (wavefrontMode || inverseModdownMode || packingScheduleMode || !fusedPointwiseAccumulation)
        throw std::invalid_argument("allopt admits serial packing and direct accumulation only");
    PreparePublicChamAllOpt(p);
#endif
    return p;
}
class PublicChamTowerWorker;
#if defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT) && defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN)
class PublicChamTowerWorker {
  public:
    PublicChamTowerWorker() : thread_([this] { loop(); }) {}
    PublicChamTowerWorker(const PublicChamTowerWorker &) = delete;
    PublicChamTowerWorker &operator=(const PublicChamTowerWorker &) = delete;
    ~PublicChamTowerWorker() {
        {
            std::lock_guard<std::mutex> guard(mutex_);
            stop_ = true;
        }
        ready_.notify_one();
        thread_.join();
    }
    void submit(std::function<void()> task) {
        std::lock_guard<std::mutex> guard(mutex_);
        if (pending_ || done_ || stop_) throw std::logic_error("public tower worker busy");
        task_ = std::move(task);
        pending_ = true;
        ready_.notify_one();
    }
    std::pair<uint64_t, uint64_t> take() {
        std::unique_lock<std::mutex> guard(mutex_);
        finished_.wait(guard, [&] { return done_; });
        done_ = false;
        if (error_) {
            auto error = error_;
            error_ = nullptr;
            std::rethrow_exception(error);
        }
        return {start_, end_};
    }
  private:
    void loop() {
        for (;;) {
            std::unique_lock<std::mutex> guard(mutex_);
            ready_.wait(guard, [&] { return pending_ || stop_; });
            if (stop_) return;
            auto task = std::move(task_);
            pending_ = false;
            guard.unlock();
            std::exception_ptr error;
            const uint64_t start = ticks();
            try { task(); } catch (...) { error = std::current_exception(); }
            const uint64_t end = ticks();
            guard.lock();
            start_ = start;
            end_ = end;
            error_ = error;
            done_ = true;
            guard.unlock();
            finished_.notify_one();
        }
    }
    std::mutex mutex_;
    std::condition_variable ready_, finished_;
    bool pending_{}, done_{}, stop_{};
    std::function<void()> task_;
    std::exception_ptr error_;
    uint64_t start_{}, end_{};
    std::thread thread_;
};
#endif

static RawRnsCiphertext EvalPublicChamGaloisInternal(const RawRnsCiphertext &a, const PublicChamKey &key,
                                      const QpToQParameters &p,
                                      const std::vector<PublicChamNttPlan> &plans,
                                      PublicChamStats *stats, bool fusedPointwiseAccumulation,
                                      unsigned wavefrontMode, unsigned inverseModdownMode,
                                      PublicChamTowerWorker *towerWorker,
                                      PublicChamTowerWorker *qTowerWorker = nullptr,
                                      bool earlyQInverse = false) {
    if (key.terms.size() != 2 || a.moduli != p.retainedModuli || a.ringDimension != p.ringDimension)
        throw std::invalid_argument("public KS identity");
    if (earlyQInverse && (!towerWorker || inverseModdownMode != 2))
        throw std::invalid_argument("early Q inverse requires a P tower worker and mode 2");
    auto rotated = automorph(a, key.index);
#ifdef PUBLIC_CHAM_ALLOPT
    if (wavefrontMode || inverseModdownMode || towerWorker || qTowerWorker || earlyQInverse)
        throw std::invalid_argument("allopt context is serial only");
    auto optimized = EvalPublicChamAllOpt(rotated, key, p, plans, stats);
    if (!publicChamAllOptVerifyNodes) return optimized;
    // The retained original implementation is an independent per-node oracle.
    // Its work is verification-only and never included in performance stats.
    stats = nullptr;
#endif
    auto qp = p.retainedModuli;
    qp.push_back(p.specialModulus);
    auto accum = AllocateRawRnsCiphertext(p.ringDimension, 2, qp);
    auto computeTower = [&](size_t t, PublicChamStats *stats) {
        std::vector<uint64_t> sums[2] = {std::vector<uint64_t>(p.ringDimension),
                                         std::vector<uint64_t>(p.ringDimension)};
        if (!wavefrontMode) {
        for (size_t j = 0; j < 2; j++) {
            auto d = poly(rotated, 1, j);
#ifdef PUBLIC_CHAM_RANGE_REDUCTION
            PublicChamReduceCanonicalRange(d.data(), d.size(), p.retainedModuli[j], qp[t]);
#else
            for (auto &x : d)
                x %= qp[t];
#endif
            d = Transform(d, plans[t]);
            if (stats)
                stats->decompositionForward++;
            const auto &k = key.terms[j];
            if (k.moduli != qp || k.ringDimension != p.ringDimension)
                throw std::invalid_argument("key QP identity");
            for (uint32_t c = 0; c < 2; c++) {
                if (fusedPointwiseAccumulation) {
                    DirectProductAccumulate(sums[c].data(), d.data(), &k.At(c, t, 0),
                                            p.ringDimension, qp[t]);
                    if (stats)
                        stats->fusedPointwiseProducts++;
                } else {
                    auto v = NttPointwiseProduct(d, poly(k, c, t), qp[t]);
                    accumulate(sums[c], v, qp[t]);
                    if (stats)
                        stats->materializedPointwiseProducts++;
                }
                if (stats)
                    stats->keyProducts++;
            }
        }
        } else {
            auto d0 = poly(rotated, 1, 0), d1 = poly(rotated, 1, 1);
            for (auto &x : d0) x %= qp[t];
            for (auto &x : d1) x %= qp[t];
            d0 = Transform(d0, plans[t]);
            d1 = Transform(d1, plans[t], false, true);
            const auto &k0 = key.terms[0], &k1 = key.terms[1];
            if (k0.moduli != qp || k1.moduli != qp || k0.ringDimension != p.ringDimension || k1.ringDimension != p.ringDimension)
                throw std::invalid_argument("wavefront key QP identity");
            const auto &twiddle = plans[t].forwardTwiddles.back();
            if (wavefrontMode == 1) {
#ifdef COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT
                public_cham_wavefront_last_mac_rvv(d1.data(), d0.data(), &k0.At(0, t, 0), &k0.At(1, t, 0),
                    &k1.At(0, t, 0), &k1.At(1, t, 0), sums[0].data(), sums[1].data(), twiddle.data(), d1.size(), qp[t], 1);
#else
                for (uint32_t c = 0; c < 2; ++c)
                    DirectProductAccumulate(sums[c].data(), d0.data(), &k0.At(c, t, 0), p.ringDimension, qp[t]);
                for (size_t i = 0; i < d1.size() / 2; ++i) {
                    auto a = d1[i], b = mul(d1[i + d1.size() / 2], twiddle[i], qp[t]);
                    d1[i] = add(a, b, qp[t]); d1[i + d1.size() / 2] = sub(a, b, qp[t]);
                }
#endif
            } else {
#ifdef COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT
                public_cham_wavefront_last_mac_rvv(d1.data(), d0.data(), &k0.At(0, t, 0), &k0.At(1, t, 0),
                    &k1.At(0, t, 0), &k1.At(1, t, 0), sums[0].data(), sums[1].data(), twiddle.data(), d1.size(), qp[t], wavefrontMode);
#else
                for (size_t i = 0; i < d1.size() / 2; ++i) {
                    auto a = d1[i], b = mul(d1[i + d1.size() / 2], twiddle[i], qp[t]);
                    const uint64_t ready[] = {add(a, b, qp[t]), sub(a, b, qp[t])};
                    for (unsigned side = 0; side < 2; ++side) {
                        const size_t index = i + side * d1.size() / 2;
                        for (uint32_t c = 0; c < 2; ++c) {
                            sums[c][index] = add(sums[c][index], mul(d0[index], k0.At(c, t, index), qp[t]), qp[t]);
                            if (wavefrontMode == 3)
                                sums[c][index] = add(sums[c][index], mul(ready[side], k1.At(c, t, index), qp[t]), qp[t]);
                        }
                        if (wavefrontMode == 2) d1[index] = ready[side];
                    }
                }
#endif
            }
            if (wavefrontMode != 3)
                for (uint32_t c = 0; c < 2; ++c)
                    DirectProductAccumulate(sums[c].data(), d1.data(), &k1.At(c, t, 0), p.ringDimension, qp[t]);
            if (stats) {
                stats->decompositionForward += 2; stats->keyProducts += 4;
                stats->fusedPointwiseProducts += 4; stats->wavefrontTowers++;
                stats->wavefrontFinalMaterializedWords += wavefrontMode == 3 ? 0 : p.ringDimension;
            }
        }
        for (uint32_t c = 0; c < 2; c++) {
            put(accum, c, t, inverseModdownMode ? sums[c] : Transform(sums[c], plans[t], true));
            if (stats && !inverseModdownMode)
                stats->keyInverse++;
        }
    };
#if defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT) && defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN)
    if (towerWorker) {
        PublicChamStats workerStats, qWorkerStats;
        auto prepareQInverse = [&](size_t t) {
            for (uint32_t c = 0; c < 2; ++c)
                put(accum, c, t, Transform(poly(accum, c, t), plans[t], true, true));
        };
        towerWorker->submit([&] {
            computeTower(2, &workerStats);
            for (uint32_t c = 0; c < 2; ++c)
                put(accum, c, 2, Transform(poly(accum, c, 2), plans[2], true));
        });
        if (qTowerWorker) {
            try { qTowerWorker->submit([&] {
                computeTower(1, &qWorkerStats);
                if (earlyQInverse) prepareQInverse(1);
            }); }
            catch (...) {
                auto submitError = std::current_exception();
                try { towerWorker->take(); } catch (...) {}
                std::rethrow_exception(submitError);
            }
        }
        const uint64_t mainStart = ticks();
        std::exception_ptr mainError;
        try {
            computeTower(0, stats);
            if (earlyQInverse) prepareQInverse(0);
            if (!qTowerWorker) {
                computeTower(1, stats);
                if (earlyQInverse) prepareQInverse(1);
            }
        } catch (...) { mainError = std::current_exception(); }
        const uint64_t mainEnd = ticks();
        std::pair<uint64_t, uint64_t> workerTimes{}, qWorkerTimes{};
        std::exception_ptr workerError, qWorkerError;
        try { workerTimes = towerWorker->take(); }
        catch (...) { workerError = std::current_exception(); }
        if (qTowerWorker) {
            try { qWorkerTimes = qTowerWorker->take(); }
            catch (...) { qWorkerError = std::current_exception(); }
        }
        if (mainError) std::rethrow_exception(mainError);
        if (workerError) std::rethrow_exception(workerError);
        if (qWorkerError) std::rethrow_exception(qWorkerError);
        if (stats) {
            auto addTowerStats = [&](const PublicChamStats &part) {
                stats->decompositionForward += part.decompositionForward;
                stats->keyProducts += part.keyProducts;
                stats->fusedPointwiseProducts += part.fusedPointwiseProducts;
                stats->wavefrontTowers += part.wavefrontTowers;
                stats->wavefrontFinalMaterializedWords += part.wavefrontFinalMaterializedWords;
            };
            addTowerStats(workerStats);
            if (qTowerWorker) addTowerStats(qWorkerStats);
            stats->keyTowerParallelCalls++;
            if (earlyQInverse) stats->keyTowerEarlyInverseCalls++;
            const uint64_t overlapStart = std::max(mainStart, workerTimes.first);
            const uint64_t overlapEnd = std::min(mainEnd, workerTimes.second);
            if (overlapEnd > overlapStart)
                stats->keyTowerParallelOverlapCycles += overlapEnd - overlapStart;
            if (qTowerWorker) {
                stats->keyTowerThreeWayCalls++;
                const uint64_t threeStart = std::max({mainStart, workerTimes.first, qWorkerTimes.first});
                const uint64_t threeEnd = std::min({mainEnd, workerTimes.second, qWorkerTimes.second});
                if (threeEnd > threeStart)
                    stats->keyTowerThreeWayOverlapCycles += threeEnd - threeStart;
            }
        }
    } else
#endif
        for (size_t t = 0; t < 3; ++t) computeTower(t, stats);
    RawRnsCiphertext out;
    if (!inverseModdownMode) {
        auto moddownStart = ticks();
        out = ModDown(accum, p, plans);
        if (stats) stats->keyModDownCycles += ticks() - moddownStart;
    } else {
        // Every Q coefficient depends on the matching P coefficient. Finish P
        // first, then consume each Q final butterfly as soon as its tile is ready.
        if (!towerWorker)
            for (uint32_t c = 0; c < 2; ++c)
                put(accum, c, 2, Transform(poly(accum, c, 2), plans[2], true));
        out = AllocateRawRnsCiphertext(p.ringDimension, 2, p.retainedModuli);
        for (size_t t = 0; t < 2; ++t)
            for (uint32_t c = 0; c < 2; ++c) {
#ifdef COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN
                if (!earlyQInverse)
                    put(accum, c, t, Transform(poly(accum, c, t), plans[t], true, true));
                public_cham_inverse_moddown_rvv(
                    &accum.At(c, t, 0), &accum.At(c, 2, 0), &out.At(c, t, 0),
                    plans[t].inverseTwiddles.back().data(),
                    plans[t].inverseTwistAndN.data(), p.ringDimension,
                    p.retainedModuli[t], p.specialModulus, plans[t].inverseP,
                    inverseModdownMode);
#else
                put(accum, c, t, Transform(poly(accum, c, t), plans[t], true));
                auto modded = ModDown(accum, p, plans);
                put(out, c, t, poly(modded, c, t));
#endif
            }
        if (stats) {
            stats->keyInverse += 6;
            stats->inverseModdownTowers += 4;
            stats->inverseModdownFinalMaterializedWords +=
                inverseModdownMode == 3 ? 0 : 4 * p.ringDimension;
        }
    }
    for (size_t t = 0; t < 2; t++) {
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_PACKING
        coefficient_hmvp_raw_accumulate_rvv(&out.At(0, t, 0), &rotated.At(0, t, 0), p.ringDimension,
                                            qp[t]);
#else
        for (uint32_t i = 0; i < p.ringDimension; i++)
            out.At(0, t, i) = add(out.At(0, t, i), rotated.At(0, t, i), qp[t]);
#endif
    }
    if (stats) {
        stats->keySwitches++;
        stats->keyModDown++;
    }
#ifdef PUBLIC_CHAM_ALLOPT
    if (out.coefficients != optimized.coefficients)
        throw std::runtime_error("allopt per-node Galois oracle mismatch key=" + std::to_string(key.index));
    ++publicChamAllOptVerifiedNodes;
    return optimized;
#else
    return out;
#endif
}
RawRnsCiphertext EvalPublicChamGalois(const RawRnsCiphertext &a, const PublicChamKey &key,
                                      const QpToQParameters &p,
                                      const std::vector<PublicChamNttPlan> &plans,
                                      PublicChamStats *stats, bool fusedPointwiseAccumulation,
                                      unsigned wavefrontMode, unsigned inverseModdownMode) {
    return EvalPublicChamGaloisInternal(a, key, p, plans, stats, fusedPointwiseAccumulation,
                                       wavefrontMode, inverseModdownMode, nullptr);
}
#if defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT) && defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN)
// Two independent reduction siblings use the same key. Interleave their
// complete QP accumulation towers, then finalize each with its own P residue.
std::pair<RawRnsCiphertext, RawRnsCiphertext> EvalPublicChamGaloisPair(
    const RawRnsCiphertext &a, const RawRnsCiphertext &b, const PublicChamKey &key,
    const QpToQParameters &p, const std::vector<PublicChamNttPlan> &plans,
    PublicChamStats *stats) {
    if (key.terms.size() != 2 || a.moduli != p.retainedModuli || b.moduli != p.retainedModuli ||
        a.ringDimension != p.ringDimension || b.ringDimension != p.ringDimension)
        throw std::invalid_argument("public paired KS identity");
    auto qp = p.retainedModuli;
    qp.push_back(p.specialModulus);
    for (const auto &term : key.terms)
        if (term.moduli != qp || term.ringDimension != p.ringDimension)
            throw std::invalid_argument("public paired key QP identity");
    RawRnsCiphertext rotated[2] = {automorph(a, key.index), automorph(b, key.index)};
    RawRnsCiphertext accum[2] = {AllocateRawRnsCiphertext(p.ringDimension, 2, qp),
                                 AllocateRawRnsCiphertext(p.ringDimension, 2, qp)};
    const auto &k0 = key.terms[0], &k1 = key.terms[1];
    for (size_t t = 0; t < 3; ++t) {
        for (unsigned node = 0; node < 2; ++node) {
            auto d0 = poly(rotated[node], 1, 0), d1 = poly(rotated[node], 1, 1);
            for (auto &x : d0) x %= qp[t];
            for (auto &x : d1) x %= qp[t];
            d0 = Transform(d0, plans[t]);
            d1 = Transform(d1, plans[t], false, true);
            std::vector<uint64_t> sums0(p.ringDimension), sums1(p.ringDimension);
            public_cham_wavefront_last_mac_rvv(
                d1.data(), d0.data(), &k0.At(0, t, 0), &k0.At(1, t, 0),
                &k1.At(0, t, 0), &k1.At(1, t, 0), sums0.data(), sums1.data(),
                plans[t].forwardTwiddles.back().data(), p.ringDimension, qp[t], 3);
            put(accum[node], 0, t, sums0);
            put(accum[node], 1, t, sums1);
            if (stats) {
                stats->decompositionForward += 2;
                stats->keyProducts += 4;
                stats->fusedPointwiseProducts += 4;
                stats->wavefrontTowers++;
            }
        }
    }
    auto finalize = [&](unsigned node) {
        for (unsigned c = 0; c < 2; ++c)
            put(accum[node], c, 2, Transform(poly(accum[node], c, 2), plans[2], true));
        auto out = AllocateRawRnsCiphertext(p.ringDimension, 2, p.retainedModuli);
        for (size_t t = 0; t < 2; ++t)
            for (unsigned c = 0; c < 2; ++c) {
                put(accum[node], c, t, Transform(poly(accum[node], c, t), plans[t], true, true));
                public_cham_inverse_moddown_rvv(
                    &accum[node].At(c, t, 0), &accum[node].At(c, 2, 0), &out.At(c, t, 0),
                    plans[t].inverseTwiddles.back().data(), plans[t].inverseTwistAndN.data(),
                    p.ringDimension, p.retainedModuli[t], p.specialModulus,
                    plans[t].inverseP, 2);
            }
        for (size_t t = 0; t < 2; ++t) {
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_PACKING
            coefficient_hmvp_raw_accumulate_rvv(&out.At(0, t, 0), &rotated[node].At(0, t, 0),
                                                p.ringDimension, qp[t]);
#else
            for (uint32_t i = 0; i < p.ringDimension; ++i)
                out.At(0, t, i) = add(out.At(0, t, i), rotated[node].At(0, t, i), qp[t]);
#endif
        }
        if (stats) {
            stats->keyInverse += 6;
            stats->inverseModdownTowers += 4;
            stats->inverseModdownFinalMaterializedWords += 4 * p.ringDimension;
            stats->keySwitches++;
            stats->keyModDown++;
        }
        return out;
    };
    return {finalize(0), finalize(1)};
}

class PublicChamSiblingWorker {
  public:
    struct Result {
        RawRnsCiphertext ciphertext;
        PublicChamStats stats;
        uint64_t start{}, end{};
    };
    PublicChamSiblingWorker(const QpToQParameters &p,
                            const std::vector<PublicChamNttPlan> &plans, bool towerParallel,
                            bool earlyQInverse = false, bool threeWay = false)
        : p_(p), plans_(plans), earlyQInverse_(earlyQInverse),
          towerWorker_(towerParallel ? std::make_unique<PublicChamTowerWorker>() : nullptr),
          qTowerWorker_(threeWay ? std::make_unique<PublicChamTowerWorker>() : nullptr),
          thread_([this] { loop(); }) {}
    PublicChamSiblingWorker(const PublicChamSiblingWorker &) = delete;
    PublicChamSiblingWorker &operator=(const PublicChamSiblingWorker &) = delete;
    ~PublicChamSiblingWorker() {
        {
            std::lock_guard<std::mutex> guard(mutex_);
            stop_ = true;
        }
        ready_.notify_one();
        thread_.join();
    }
    void submit(RawRnsCiphertext input, const PublicChamKey &key) {
        std::lock_guard<std::mutex> guard(mutex_);
        if (pending_ || done_ || stop_)
            throw std::logic_error("public sibling worker busy");
        input_ = std::move(input);
        key_ = &key;
        pending_ = true;
        ready_.notify_one();
    }
    Result take() {
        std::unique_lock<std::mutex> guard(mutex_);
        finished_.wait(guard, [&] { return done_; });
        done_ = false;
        if (error_) {
            auto error = error_;
            error_ = nullptr;
            std::rethrow_exception(error);
        }
        return {std::move(result_), resultStats_, start_, end_};
    }

  private:
    void loop() {
        for (;;) {
            std::unique_lock<std::mutex> guard(mutex_);
            ready_.wait(guard, [&] { return pending_ || stop_; });
            if (stop_) return;
            auto input = std::move(input_);
            const auto *key = key_;
            pending_ = false;
            guard.unlock();
            RawRnsCiphertext result;
            PublicChamStats localStats;
            std::exception_ptr error;
            uint64_t start = ticks(), end = start;
            try {
                result = EvalPublicChamGaloisInternal(input, *key, p_, plans_, &localStats,
                                                      true, 3, 2, towerWorker_.get(), qTowerWorker_.get(),
                                                      earlyQInverse_);
            } catch (...) {
                error = std::current_exception();
            }
            end = ticks();
            guard.lock();
            result_ = std::move(result);
            resultStats_ = localStats;
            start_ = start;
            end_ = end;
            error_ = error;
            done_ = true;
            guard.unlock();
            finished_.notify_one();
        }
    }
    const QpToQParameters &p_;
    const std::vector<PublicChamNttPlan> &plans_;
    bool earlyQInverse_;
    std::unique_ptr<PublicChamTowerWorker> towerWorker_;
    std::unique_ptr<PublicChamTowerWorker> qTowerWorker_;
    std::mutex mutex_;
    std::condition_variable ready_, finished_;
    bool pending_{}, done_{}, stop_{};
    RawRnsCiphertext input_, result_;
    const PublicChamKey *key_{};
    PublicChamStats resultStats_;
    uint64_t start_{}, end_{};
    std::exception_ptr error_;
    std::thread thread_;
};

void AddPublicChamKeyStats(PublicChamStats &total, const PublicChamStats &part) {
    total.keySwitches += part.keySwitches;
    total.decompositionForward += part.decompositionForward;
    total.keyProducts += part.keyProducts;
    total.keyInverse += part.keyInverse;
    total.keyModDown += part.keyModDown;
    total.materializedPointwiseProducts += part.materializedPointwiseProducts;
    total.fusedPointwiseProducts += part.fusedPointwiseProducts;
    total.wavefrontTowers += part.wavefrontTowers;
    total.wavefrontFinalMaterializedWords += part.wavefrontFinalMaterializedWords;
    total.inverseModdownTowers += part.inverseModdownTowers;
    total.inverseModdownFinalMaterializedWords += part.inverseModdownFinalMaterializedWords;
    total.keyModDownCycles += part.keyModDownCycles;
    total.keyTowerParallelCalls += part.keyTowerParallelCalls;
    total.keyTowerParallelOverlapCycles += part.keyTowerParallelOverlapCycles;
    total.keyTowerThreeWayCalls += part.keyTowerThreeWayCalls;
    total.keyTowerThreeWayOverlapCycles += part.keyTowerThreeWayOverlapCycles;
    total.keyTowerEarlyInverseCalls += part.keyTowerEarlyInverseCalls;
}
#endif
RawRnsCiphertext EvalPublicCham(const PublicChamPrepared &prepared, PublicChamStats *stats) {
    const auto &f = prepared.fixture;
    const auto &p = f.parameters;
    PublicChamStats s;
    uint64_t start = ticks(), rstart = start;
    std::vector<RawRnsCiphertext> inputNtt;
    for (const auto &c : f.inputs) {
        auto transformed = AllocateRawRnsCiphertext(p.ringDimension, 2, c.moduli);
        for (size_t t = 0; t < c.moduli.size(); ++t)
            for (uint32_t component = 0; component < 2; ++component)
                put(transformed, component, t,
                    Transform(poly(c, component, t), prepared.nttPlans[t]));
        inputNtt.push_back(std::move(transformed));
        s.inputForward += 6;
    }
    uint32_t padded = ceil2(f.rows);
    std::vector<RawRnsCiphertext> leaves(padded);
    size_t colBlocks = f.inputs.size(), rowBlocks = f.weights.size() / colBlocks;
    if (f.weights.size() != rowBlocks * colBlocks || rowBlocks * f.subRows != padded)
        throw std::invalid_argument("public packed shape");
    auto keyFor = [&](uint32_t g) -> const PublicChamKey & {
        for (const auto &k : prepared.nttKeys)
            if (k.index == g)
                return k;
        throw std::invalid_argument("public missing Galois key");
    };
    // Mode 10 consumes a complete row block serially. Mode 11 hands each
    // extracted leaf to an independent subtree worker without changing shape.
    std::vector<std::vector<std::unique_ptr<RawRnsCiphertext>>> readyTree;
    if (prepared.packingScheduleMode == 10 || prepared.packingScheduleMode == 11)
        for (uint32_t width = padded;; width >>= 1) {
            readyTree.emplace_back(width);
            if (width == 1) break;
        }
    auto releaseReadyAncestors = [&](uint32_t leaf, RawRnsCiphertext value,
                                     PublicChamStats &treeStats,
                                     std::vector<std::pair<uint64_t, uint64_t>> *intervals = nullptr) {
        auto &base = readyTree.front();
        if (base[leaf]) throw std::logic_error("public duplicate ready leaf");
        base[leaf] = std::make_unique<RawRnsCiphertext>(std::move(value));
        uint32_t index = leaf;
        for (size_t level = 0; level + 1 < readyTree.size(); ++level) {
            auto &current = readyTree[level];
            const uint32_t half = current.size() / 2;
            const uint32_t parent = index % half;
            if (!current[parent] || !current[parent + half]) break;
            const auto reductionStart = ticks();
            auto shifted = mono(*current[parent + half], p.ringDimension / (1u << (level + 1)));
            auto sum = combine(*current[parent], shifted);
            auto diff = combine(*current[parent], shifted, true);
            current[parent].reset();
            current[parent + half].reset();
            ++treeStats.reductions;
            const auto keyStart = ticks();
            auto switched = EvalPublicChamGaloisInternal(
                diff, keyFor((1u << (level + 1)) + 1), p, prepared.nttPlans, &treeStats,
                prepared.fusedPointwiseAccumulation, prepared.wavefrontMode,
                prepared.inverseModdownMode, nullptr, nullptr, false);
            treeStats.keySwitchCycles += ticks() - keyStart;
            readyTree[level + 1][parent] =
                std::make_unique<RawRnsCiphertext>(combine(std::move(sum), switched));
            if (intervals) intervals->emplace_back(reductionStart, ticks());
            ++treeStats.packingEarlyReductions;
            index = parent;
        }
    };
    struct ReadyLeafJob {
        uint32_t row;
        size_t block;
        RawRnsCiphertext value;
    };
    std::deque<ReadyLeafJob> readyJobs;
    std::mutex readyMutex;
    std::condition_variable readyCondition;
    bool readyClosed = false;
    std::exception_ptr readyError;
    PublicChamStats readyStats;
    std::vector<std::pair<uint64_t, uint64_t>> readyIntervals;
    std::thread readyWorker;
    if (prepared.packingScheduleMode == 11)
        readyWorker = std::thread([&] {
            try {
                for (;;) {
                    ReadyLeafJob job;
                    {
                        std::unique_lock<std::mutex> lock(readyMutex);
                        readyCondition.wait(lock, [&] { return readyClosed || !readyJobs.empty(); });
                        if (readyJobs.empty()) break;
                        job = std::move(readyJobs.front());
                        readyJobs.pop_front();
                    }
                    const auto before = readyStats.packingEarlyReductions;
                    releaseReadyAncestors(job.row, std::move(job.value), readyStats,
                                          &readyIntervals);
                    if (job.block + 1 < rowBlocks)
                        readyStats.packingEarlyBeforeLastBlock +=
                            readyStats.packingEarlyReductions - before;
                }
            } catch (...) {
                readyError = std::current_exception();
            }
        });
    auto closeReadyWorker = [&] {
        if (!readyWorker.joinable()) return;
        {
            std::lock_guard<std::mutex> lock(readyMutex);
            readyClosed = true;
        }
        readyCondition.notify_one();
        readyWorker.join();
    };
    try {
    for (size_t b = 0; b < rowBlocks; b++) {
        auto acc = AllocateRawRnsCiphertext(p.ringDimension, 2, f.inputs[0].moduli);
        for (size_t j = 0; j < colBlocks; j++) {
            const auto &w = f.weights[b * colBlocks + j];
            for (size_t t = 0; t < 3; t++) {
                auto wt = Transform(poly(w, 0, t), prepared.nttPlans[t]);
                s.weightForward++;
                for (uint32_t c = 0; c < 2; c++) {
                    if (prepared.fusedPointwiseAccumulation) {
                        DirectProductAccumulate(&acc.At(c, t, 0), &inputNtt[j].At(c, t, 0),
                                                wt.data(), p.ringDimension, w.moduli[t]);
                        s.fusedPointwiseProducts++;
                    } else {
                        auto product =
                            NttPointwiseProduct(poly(inputNtt[j], c, t), wt, w.moduli[t]);
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_PACKING
                        coefficient_hmvp_raw_accumulate_rvv(&acc.At(c, t, 0), product.data(),
                                                            p.ringDimension, w.moduli[t]);
#else
                        for (uint32_t i = 0; i < p.ringDimension; ++i)
                            acc.At(c, t, i) = add(acc.At(c, t, i), product[i], w.moduli[t]);
#endif
                        s.materializedPointwiseProducts++;
                    }
                }
            }
            s.rowProducts++;
        }
        for (size_t t = 0; t < 3; t++)
            for (uint32_t c = 0; c < 2; c++) {
                put(acc, c, t, Transform(poly(acc, c, t), prepared.nttPlans[t], true));
                s.rowInverse++;
            }
        auto moddownStart = ticks();
        auto q = ModDown(acc, p, prepared.nttPlans);
        s.rowModDownCycles += ticks() - moddownStart;
        s.rowModDown++;
        s.rowCycles += ticks() - rstart;
        auto estart = ticks();
        for (uint32_t r = 0; r < f.subRows; r++) {
            uint32_t row = f.weightRowMap[b * colBlocks * f.subRows + r];
            if (row >= padded)
                throw std::invalid_argument("row map");
            // GS butterflies halve at every stage: inverse NTT is normalized.
            // VPU4's extra N^-1 normalizes PACKLWES, not the inverse transform.
            auto leaf =
                LiftRawRnsLweToRlwe(ExtractCoefficientRawRns(q, (r + 1) * f.subColumns - 1));
            for (size_t t = 0; t < 2; t++) {
                auto inv = prepared.nttPlans[t].inverseN;
                for (uint32_t c = 0; c < 2; ++c) {
#ifdef COEFFICIENT_HMVP_USE_RVV_RAW_PACKING
                    coefficient_hmvp_raw_scale_rvv(&leaf.At(c, t, 0), &leaf.At(c, t, 0),
                                                   p.ringDimension, inv, p.retainedModuli[t]);
#else
                    for (uint32_t i = 0; i < p.ringDimension; ++i)
                        leaf.At(c, t, i) = mul(leaf.At(c, t, i), inv, p.retainedModuli[t]);
#endif
                }
            }
            if (prepared.packingScheduleMode == 11) {
                {
                    std::lock_guard<std::mutex> lock(readyMutex);
                    readyJobs.push_back({row, b, std::move(leaf)});
                }
                readyCondition.notify_one();
            } else {
                leaves[row] = std::move(leaf);
            }
            s.extraction++;
        }
        s.extractionCycles += ticks() - estart;
        if (prepared.packingScheduleMode == 10) {
            const auto earlyStart = ticks();
            for (uint32_t r = 0; r < f.subRows; ++r)
                releaseReadyAncestors(f.weightRowMap[b * colBlocks * f.subRows + r],
                                      std::move(leaves[f.weightRowMap[b * colBlocks * f.subRows + r]]),
                                      s);
            const auto elapsed = ticks() - earlyStart;
            s.treeCycles += elapsed;
            s.packingCycles += elapsed;
            if (b + 1 < rowBlocks)
                s.packingEarlyBeforeLastBlock = s.packingEarlyReductions;
        }
        rstart = ticks();
    }
    } catch (...) {
        closeReadyWorker();
        throw;
    }
    auto pstart = ticks();
    if (prepared.packingScheduleMode == 11) {
        closeReadyWorker();
        if (readyError) std::rethrow_exception(readyError);
#if defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT) && defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN)
        AddPublicChamKeyStats(s, readyStats);
#endif
        s.reductions += readyStats.reductions;
        s.keySwitchCycles += readyStats.keySwitchCycles;
        s.packingEarlyReductions += readyStats.packingEarlyReductions;
        s.packingEarlyBeforeLastBlock += readyStats.packingEarlyBeforeLastBlock;
        for (const auto &interval : readyIntervals) {
            s.treeCycles += interval.second - interval.first;
            if (interval.first < pstart)
                s.packingWorkerOverlapCycles += std::min(interval.second, pstart) -
                                                interval.first;
        }
    }
#if defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT) && defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN)
    std::unique_ptr<PublicChamSiblingWorker> siblingWorker;
    if (prepared.packingScheduleMode == 3 || prepared.packingScheduleMode == 5 ||
        prepared.packingScheduleMode == 8 || prepared.packingScheduleMode == 9)
        siblingWorker = std::make_unique<PublicChamSiblingWorker>(p, prepared.nttPlans,
                                                                  prepared.packingScheduleMode == 5 ||
                                                                      prepared.packingScheduleMode == 8 ||
                                                                      prepared.packingScheduleMode == 9,
                                                                  prepared.packingScheduleMode == 8 ||
                                                                      prepared.packingScheduleMode == 9,
                                                                  prepared.packingScheduleMode == 9);
    std::unique_ptr<PublicChamTowerWorker> towerWorker;
    if (prepared.packingScheduleMode == 4 || prepared.packingScheduleMode == 5 ||
        prepared.packingScheduleMode == 6 || prepared.packingScheduleMode == 7 ||
        prepared.packingScheduleMode == 8 || prepared.packingScheduleMode == 9)
        towerWorker = std::make_unique<PublicChamTowerWorker>();
    std::unique_ptr<PublicChamTowerWorker> qTowerWorker;
    if (prepared.packingScheduleMode == 6 || prepared.packingScheduleMode == 7 ||
        prepared.packingScheduleMode == 9)
        qTowerWorker = std::make_unique<PublicChamTowerWorker>();
#endif
    std::function<RawRnsCiphertext(uint32_t, uint32_t, uint32_t)> reduce = [&](uint32_t first,
                                                                               uint32_t step,
                                                                               uint32_t count) {
        if (count == 1)
            return leaves[first];
        auto e = reduce(first, step * 2, count / 2), o = reduce(first + step, step * 2, count / 2);
        auto shift = mono(o, p.ringDimension / count);
        auto sum = combine(e, shift), diff = combine(e, shift, true);
        s.reductions++;
        auto keyStart = ticks();
        auto switched = EvalPublicChamGaloisInternal(diff, keyFor(count + 1), p, prepared.nttPlans, &s,
                                            prepared.fusedPointwiseAccumulation, prepared.wavefrontMode,
                                            prepared.inverseModdownMode,
#if defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT) && defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN)
                                            towerWorker.get(), qTowerWorker.get(),
                                            prepared.packingScheduleMode == 7 ||
                                                prepared.packingScheduleMode == 8 ||
                                                prepared.packingScheduleMode == 9
#else
                                            nullptr, nullptr
#endif
                                            );
        s.keySwitchCycles += ticks() - keyStart;
        return combine(sum, switched);
    };
    auto treeStart = ticks();
    RawRnsCiphertext out;
    if (prepared.packingScheduleMode == 10 || prepared.packingScheduleMode == 11) {
        if (!readyTree.back().front()) throw std::logic_error("public ready tree incomplete");
        out = std::move(*readyTree.back().front());
    } else if (!prepared.packingScheduleMode || prepared.packingScheduleMode == 4 ||
        prepared.packingScheduleMode == 6 || prepared.packingScheduleMode == 7) {
        out = reduce(0, 1, padded);
    } else {
        // At each level, all siblings use the same Galois key. The pairing
        // follows reduce(first, step, count): first with first + padded/count.
        auto current = std::move(leaves);
        for (uint32_t count = 2; count <= padded; count <<= 1) {
            const size_t half = current.size() / 2;
            std::vector<RawRnsCiphertext> next;
            next.reserve(half);
            const auto &key = keyFor(count + 1);
            for (size_t i = 0; i < half;) {
#if defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT) && defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN)
                if ((prepared.packingScheduleMode == 3 || prepared.packingScheduleMode == 5 ||
                     prepared.packingScheduleMode == 8 || prepared.packingScheduleMode == 9) && i + 1 < half) {
                    auto shift0 = mono(current[i + half], p.ringDimension / count);
                    auto sum0 = combine(current[i], shift0);
                    auto diff0 = combine(current[i], shift0, true);
                    auto shift1 = mono(current[i + 1 + half], p.ringDimension / count);
                    auto sum1 = combine(current[i + 1], shift1);
                    auto diff1 = combine(current[i + 1], shift1, true);
                    s.reductions += 2;
                    auto keyStart = ticks();
                    siblingWorker->submit(std::move(diff1), key);
                    PublicChamStats mainStats;
                    auto mainStart = ticks();
                    auto switched0 = EvalPublicChamGaloisInternal(
                        diff0, key, p, prepared.nttPlans, &mainStats,
                        prepared.fusedPointwiseAccumulation, prepared.wavefrontMode,
                        prepared.inverseModdownMode, towerWorker.get(), qTowerWorker.get(),
                        prepared.packingScheduleMode == 8 || prepared.packingScheduleMode == 9);
                    auto mainEnd = ticks();
                    auto workerResult = siblingWorker->take();
                    s.keySwitchCycles += ticks() - keyStart;
                    AddPublicChamKeyStats(s, mainStats);
                    AddPublicChamKeyStats(s, workerResult.stats);
                    s.packingParallelMainCycles += mainEnd - mainStart;
                    s.packingParallelWorkerCycles += workerResult.end - workerResult.start;
                    const auto overlapStart = std::max(mainStart, workerResult.start);
                    const auto overlapEnd = std::min(mainEnd, workerResult.end);
                    if (overlapEnd > overlapStart)
                        s.packingParallelOverlapCycles += overlapEnd - overlapStart;
                    next.push_back(combine(std::move(sum0), switched0));
                    next.push_back(combine(std::move(sum1), workerResult.ciphertext));
                    s.packingSiblingPairs++;
                    s.packingParallelPairs++;
                    i += 2;
                    continue;
                }
#endif
                if (prepared.packingScheduleMode == 2 && i + 1 < half) {
#if defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT) && defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN)
                    auto shift0 = mono(current[i + half], p.ringDimension / count);
                    auto sum0 = combine(current[i], shift0);
                    auto diff0 = combine(current[i], shift0, true);
                    auto shift1 = mono(current[i + 1 + half], p.ringDimension / count);
                    auto sum1 = combine(current[i + 1], shift1);
                    auto diff1 = combine(current[i + 1], shift1, true);
                    s.reductions += 2;
                    auto keyStart = ticks();
                    auto switched = EvalPublicChamGaloisPair(diff0, diff1, key, p,
                                                              prepared.nttPlans, &s);
                    s.keySwitchCycles += ticks() - keyStart;
                    next.push_back(combine(std::move(sum0), switched.first));
                    next.push_back(combine(std::move(sum1), switched.second));
                    s.packingSiblingPairs++;
                    i += 2;
                    continue;
#endif
                }
                auto shifted = mono(current[i + half], p.ringDimension / count);
                auto sum = combine(current[i], shifted);
                auto diff = combine(current[i], shifted, true);
                s.reductions++;
                auto keyStart = ticks();
                auto switched = EvalPublicChamGaloisInternal(diff, key, p, prepared.nttPlans, &s,
                                                    prepared.fusedPointwiseAccumulation,
                                                    prepared.wavefrontMode,
                                                    prepared.inverseModdownMode,
#if defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT) && defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN)
                                                    towerWorker.get(), qTowerWorker.get(),
                                                    prepared.packingScheduleMode == 8 ||
                                                        prepared.packingScheduleMode == 9
#else
                                                    nullptr
#endif
                                                    );
                s.keySwitchCycles += ticks() - keyStart;
                next.push_back(combine(std::move(sum), switched));
                i++;
            }
            current = std::move(next);
            s.packingLevelBatches++;
        }
        out = std::move(current.front());
    }
    if (prepared.packingScheduleMode != 10 && prepared.packingScheduleMode != 11)
        s.treeCycles = ticks() - treeStart;
    auto traceStart = ticks();
    for (uint32_t stride = p.ringDimension; stride > padded; stride >>= 1) {
        auto keyStart = ticks();
        auto switched = EvalPublicChamGaloisInternal(out, keyFor(stride + 1), p, prepared.nttPlans, &s,
                                            prepared.fusedPointwiseAccumulation, prepared.wavefrontMode,
                                            prepared.inverseModdownMode,
#if defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT) && defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN)
                                            towerWorker.get(), qTowerWorker.get(),
                                            prepared.packingScheduleMode == 7 ||
                                                prepared.packingScheduleMode == 8 ||
                                                prepared.packingScheduleMode == 9
#else
                                            nullptr, nullptr
#endif
                                            );
        s.keySwitchCycles += ticks() - keyStart;
        out = combine(out, switched);
        s.trace++;
    }
    s.traceCycles = ticks() - traceStart;
#if defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_WAVEFRONT) && defined(COEFFICIENT_HMVP_ENABLE_PUBLIC_INVERSE_MODDOWN)
    siblingWorker.reset();
    qTowerWorker.reset();
    towerWorker.reset();
#endif
    s.packingCycles += ticks() - pstart;
    std::vector<RawRnsCiphertext>().swap(inputNtt);
    std::vector<RawRnsCiphertext>().swap(leaves);
    s.onlineCycles = ticks() - start;
    s.otherCycles = s.onlineCycles - s.rowCycles - s.extractionCycles - s.packingCycles;
    if (stats)
        *stats = s;
    return out;
}
} // namespace coefficient_hmvp
