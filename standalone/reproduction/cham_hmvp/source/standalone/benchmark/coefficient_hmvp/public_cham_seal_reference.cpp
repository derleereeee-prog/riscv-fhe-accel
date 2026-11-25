// Independent reference: SEAL 3.7.2 samplers, NTT, Galois KeySwitch, and
// divide-and-round-last-modulus. Never linked into the timed RVV evaluator.
#include "../hmvp_common_dataset.h"
#include "public_cham.h"
#include <algorithm>
#include <fstream>
#include <functional>
#include <iostream>
#include <seal/seal.h>
#include <seal/util/ntt.h>
#include <seal/util/polyarithsmallmod.h>
#include <seal/util/rlwe.h>
#include <seal/util/rns.h>
#include <sstream>
using namespace seal;
using namespace coefficient_hmvp;
namespace {
uint64_t add(uint64_t a, uint64_t b, uint64_t q) { return a >= q - b ? a - (q - b) : a + b; }
uint64_t mul(uint64_t a, uint64_t b, uint64_t q) { return (static_cast<__uint128_t>(a) * b) % q; }
uint64_t powmod(uint64_t a, uint64_t n, uint64_t q) {
    uint64_t v = 1;
    for (; n; n >>= 1, a = mul(a, a, q))
        if (n & 1)
            v = mul(v, a, q);
    return v;
}
uint32_t ceil2(uint32_t x) {
    uint32_t n = 1;
    while (n < x)
        n *= 2;
    return n;
}
uint32_t rev(uint32_t x, uint32_t bits) {
    uint32_t y = 0;
    for (uint32_t i = 0; i < bits; i++) {
        y = y * 2 + (x & 1);
        x >>= 1;
    }
    return y;
}
std::vector<uint64_t> mods(const SEALContext::ContextData &d) {
    std::vector<uint64_t> m;
    for (const auto &x : d.parms().coeff_modulus())
        m.push_back(x.value());
    return m;
}
RawRnsCiphertext exportct(Ciphertext c, const SEALContext &ctx) {
    auto d = ctx.get_context_data(c.parms_id());
    auto m = mods(*d);
    uint32_t n = c.poly_modulus_degree();
    if (c.is_ntt_form())
        for (size_t k = 0; k < c.size(); k++)
            for (size_t t = 0; t < m.size(); t++)
                util::inverse_ntt_negacyclic_harvey(c.data(k) + t * n, d->small_ntt_tables()[t]);
    auto out = AllocateRawRnsCiphertext(n, c.size(), m);
    std::copy_n(c.data(), out.coefficients.size(), out.coefficients.begin());
    return out;
}
Ciphertext importct(const RawRnsCiphertext &c, const SEALContext &ctx) {
    Ciphertext out;
    out.resize(ctx, ctx.first_parms_id(), 2);
    std::copy(c.coefficients.begin(), c.coefficients.end(), out.data());
    out.is_ntt_form() = false;
    out.scale() = 1;
    return out;
}
RawRnsCiphertext galois(const RawRnsCiphertext &c, uint32_t g, const GaloisKeys &keys,
                        const SEALContext &ctx) {
    auto x = importct(c, ctx);
    Evaluator eval(ctx);
    eval.transform_to_ntt_inplace(x);
    eval.apply_galois_inplace(x, g, keys);
    return exportct(x, ctx);
}
RawRnsCiphertext combine(RawRnsCiphertext a, const RawRnsCiphertext &b, bool minus = false) {
    for (size_t t = 0; t < a.moduli.size(); t++)
        for (uint32_t k = 0; k < 2; k++)
            for (uint32_t i = 0; i < a.ringDimension; i++) {
                auto x = b.At(k, t, i);
                if (minus && x)
                    x = a.moduli[t] - x;
                a.At(k, t, i) = add(a.At(k, t, i), x, a.moduli[t]);
            }
    return a;
}
RawRnsCiphertext monomial(const RawRnsCiphertext &a, uint32_t e) {
    auto out = AllocateRawRnsCiphertext(a.ringDimension, 2, a.moduli);
    for (uint32_t k = 0; k < 2; k++)
        for (size_t t = 0; t < a.moduli.size(); t++)
            for (uint32_t i = 0; i < a.ringDimension; i++) {
                auto j = i + e;
                auto v = a.At(k, t, i);
                out.At(k, t, j % a.ringDimension) = j >= a.ringDimension && v ? a.moduli[t] - v : v;
            }
    return out;
}
void write64(std::ostream &o, uint64_t v) {
    for (unsigned i = 0; i < 8; i++)
        o.put(char(v >> (i * 8)));
}
void writect(std::ostream &o, const RawRnsCiphertext &c) {
    for (auto x : c.coefficients)
        write64(o, x);
}
} // namespace
int main(int argc, char **argv) {
    try {
        if (argc != 5 && argc != 6)
            throw std::invalid_argument("usage: seal_reference fixture N rows cols [zero|layer=FILE]");
        uint32_t n = std::stoul(argv[2]), m = std::stoul(argv[3]), k = std::stoul(argv[4]);
        if (!m || m > n || !k || n > 4096)
            throw std::invalid_argument("N4096 maximum admission");
        EncryptionParameters parms(scheme_type::ckks);
        parms.set_poly_modulus_degree(n);
        QpToQParameters p = ChamV12QpParameters();
        p.ringDimension = n;
        std::vector<Modulus> qs = {Modulus(p.retainedModuli[0]), Modulus(p.retainedModuli[1]),
                                   Modulus(p.specialModulus)};
        parms.set_coeff_modulus(qs);
        prng_seed_type seed = {0x504552465f534545ULL, 0x4348414d50554231ULL, 2, 3, 4, 5, 6, 7};
        parms.set_random_generator(std::make_shared<Blake2xbPRNGFactory>(seed));
        SEALContext ctx(parms, true, sec_level_type::none);
        if (!ctx.parameters_set())
            throw std::runtime_error(ctx.parameter_error_message());
        KeyGenerator keygen(ctx);
        const auto &sk = keygen.secret_key();
        std::vector<uint32_t> indices;
        for (uint32_t j = 2; j <= n; j *= 2)
            indices.push_back(j + 1);
        GaloisKeys gk;
        // Match SDK DeriveEvalKey's seeded serialization and SetupEvalKey expansion.
        std::stringstream keyStream;
        keygen.create_galois_keys(indices).save(keyStream);
        gk.load(ctx, keyStream);
        uint32_t padded = ceil2(m),
                 subRows =
                     std::min(padded, uint32_t(1) << (31 - __builtin_clz(n / std::min(n, k))));
        subRows = std::max(1u, subRows / 2);
        uint32_t subCols = n / ceil2(subRows), cb = (k + subCols - 1) / subCols,
                 rb = padded / subRows;
        if (cb > 4)
            throw std::invalid_argument("CHAM input split >4");
        PublicChamFixture f;
        f.parameters = p;
        f.rows = m;
        f.columns = k;
        f.baseBits = 20;
        f.subRows = subRows;
        f.subColumns = subCols;
        f.secret.ringDimension = n;
        auto secret = std::vector<uint64_t>(sk.data().data(), sk.data().data() + n);
        util::inverse_ntt_negacyclic_harvey(secret.data(),
                                            ctx.key_context_data()->small_ntt_tables()[0]);
        for (auto x : secret) {
            if (x != 0 && x != 1 && x != p.retainedModuli[0] - 1)
                throw std::runtime_error("SEAL secret distribution");
            f.secret.coefficients.push_back(x == p.retainedModuli[0] - 1 ? -1 : int8_t(x));
        }
        std::vector<uint64_t> input(k);
        std::vector<std::vector<int64_t>> matrix(m, std::vector<int64_t>(k));
        for (uint32_t i = 0; i < k; i++)
            input[i] = (i * 7 + 3) % 17;
        for (uint32_t r = 0; r < m; r++)
            for (uint32_t c = 0; c < k; c++)
                matrix[r][c] = int64_t((r * 11 + c * 5 + 1) % 19) - 9;
        uint64_t mask = (1ULL << 20) - 1;
        const bool commonPrefix = m <= hmvp_common::kHmvpRows && k <= hmvp_common::kHmvpColumns;
        if (commonPrefix) {
            const auto common = hmvp_common::DenseRandom64x64();
            for (uint32_t c = 0; c < k; ++c)
                input[c] = uint64_t(common.input[c]) & mask;
            for (uint32_t r = 0; r < m; ++r)
                for (uint32_t c = 0; c < k; ++c)
                    matrix[r][c] = common.matrix[r][c];
        }

        const bool zeroMatrix = argc == 6 && std::string(argv[5]) == "zero";
        const bool layer = argc == 6 && std::string(argv[5]).rfind("layer=", 0) == 0;
        if (layer) {
            std::ifstream data(std::string(argv[5]).substr(6));
            auto readCentered = [&]() {
                int64_t value;
                if (!(data >> value) || value < -(1 << 19) || value >= (1 << 19))
                    throw std::invalid_argument("invalid signed 20-bit layer value");
                return value;
            };
            for (auto &value : input)
                value = uint64_t(readCentered()) & mask;
            for (auto &row : matrix)
                for (auto &value : row)
                    value = readCentered();
            data >> std::ws;
            if (!data.eof())
                throw std::invalid_argument("trailing layer data");
        }
        if (argc == 6 && !zeroMatrix && !layer)
            throw std::invalid_argument("unknown reference dataset");
        if (zeroMatrix)
            for (auto &row : matrix)
                std::fill(row.begin(), row.end(), 0);
        for (uint32_t r = 0; r < m; r++) {
            int64_t sum = 0;
            for (uint32_t c = 0; c < k; c++)
                sum += matrix[r][c] * input[c];
            f.expected.push_back(uint64_t(sum) & mask);
        }
        auto qp = mods(*ctx.key_context_data());
        __uint128_t Q = __uint128_t(qp[0]) * qp[1];
        for (uint32_t b = 0; b < cb; b++) {
            Ciphertext c;
            // The SDK symmetric path serializes a seeded coefficient ciphertext.
            // DecodeSEALObjects uses unsafe_load for key-level QP ciphertexts;
            // generated canonical raw data is admitted separately by our reader.
            util::encrypt_zero_symmetric(sk, ctx, ctx.key_parms_id(), false, true, c);
            std::stringstream ciphertextStream;
            c.save(ciphertextStream);
            Ciphertext expanded;
            expanded.unsafe_load(ctx, ciphertextStream);
            auto raw = exportct(expanded, ctx);
            for (uint32_t i = 0; i < subCols && b * subCols + i < k; i++) {
                auto x = (Q * input[b * subCols + i] + (1ULL << 19)) >> 20;
                for (size_t t = 0; t < 2; t++)
                    raw.At(0, t, i) =
                        add(raw.At(0, t, i),
                            mul(uint64_t(x % qp[t]), p.specialModulus % qp[t], qp[t]), qp[t]);
            }
            f.inputs.push_back(std::move(raw));
        }
        uint32_t bits = 0;
        for (uint32_t v = padded - 1; v > 1; v >>= 1)
            bits++;
        for (uint32_t b = 0; b < rb; b++)
            for (uint32_t c = 0; c < cb; c++) {
                auto w = AllocateRawRnsCiphertext(n, 1, qp);
                for (uint32_t r = 0; r < subRows; r++) {
                    uint32_t base = b < rb / 2 ? b : padded / 2 + b - rb / 2,
                             row = base + rev(r, bits);
                    f.weightRowMap.push_back(row);
                    for (uint32_t i = 0; i < subCols && c * subCols + i < k; i++) {
                        int64_t x = row < m ? matrix[row][c * subCols + i] : 0;
                        for (size_t t = 0; t < 3; t++)
                            w.At(0, t, r * subCols + subCols - 1 - i) =
                                x < 0 ? qp[t] - uint64_t(-x) : uint64_t(x);
                    }
                }
                f.weights.push_back(std::move(w));
            }
        for (auto g : indices) {
            PublicChamKey key;
            key.index = g;
            for (const auto &term : gk.key(g))
                key.terms.push_back(exportct(term.data(), ctx));
            f.keys.push_back(std::move(key));
        }
        std::vector<RawRnsCiphertext> leaves(padded);
        for (uint32_t b = 0; b < rb; b++) {
            auto prod = AllocateRawRnsCiphertext(n, 2, qp);
            for (uint32_t j = 0; j < cb; j++)
                for (size_t t = 0; t < 3; t++) {
                    auto w = std::vector<uint64_t>(&f.weights[b * cb + j].At(0, t, 0),
                                                   &f.weights[b * cb + j].At(0, t, 0) + n);
                    util::ntt_negacyclic_harvey(w.data(),
                                                ctx.key_context_data()->small_ntt_tables()[t]);
                    for (uint32_t c = 0; c < 2; c++) {
                        auto v = std::vector<uint64_t>(&f.inputs[j].At(c, t, 0),
                                                       &f.inputs[j].At(c, t, 0) + n);
                        util::ntt_negacyclic_harvey(v.data(),
                                                    ctx.key_context_data()->small_ntt_tables()[t]);
                        for (uint32_t i = 0; i < n; i++)
                            prod.At(c, t, i) = add(prod.At(c, t, i), mul(w[i], v[i], qp[t]), qp[t]);
                    }
                }
            for (uint32_t c = 0; c < 2; c++) {
                for (size_t t = 0; t < 3; t++)
                    util::inverse_ntt_negacyclic_harvey(
                        &prod.At(c, t, 0), ctx.key_context_data()->small_ntt_tables()[t]);
                ctx.key_context_data()->rns_tool()->divide_and_round_q_last_inplace(
                    util::RNSIter(&prod.At(c, 0, 0), n), MemoryManager::GetPool());
            }
            for (uint32_t r = 0; r < subRows; r++) {
                auto leaf = AllocateRawRnsCiphertext(n, 2, p.retainedModuli);
                uint32_t at = (r + 1) * subCols - 1;
                for (size_t t = 0; t < 2; t++) {
                    auto inv = powmod(n, qp[t] - 2, qp[t]);
                    leaf.At(0, t, 0) = mul(prod.At(0, t, at), inv, qp[t]);
                    for (uint32_t i = 0; i < n; i++) {
                        uint32_t source = i <= at ? at - i : n + at - i;
                        auto x = prod.At(1, t, source);
                        if (i > at && x)
                            x = qp[t] - x;
                        uint32_t dest = i == 0 ? 0 : n - i; // LWE lift reverses the extracted mask.
                        if (i != 0 && x)
                            x = qp[t] - x;
                        leaf.At(1, t, dest) = mul(x, inv, qp[t]);
                    }
                }
                leaves[f.weightRowMap[b * cb * subRows + r]] = std::move(leaf);
            }
        }
        std::function<RawRnsCiphertext(uint32_t, uint32_t, uint32_t)> pack =
            [&](uint32_t first, uint32_t step, uint32_t count) {
                if (count == 1)
                    return leaves[first];
                auto even = pack(first, step * 2, count / 2),
                     odd = monomial(pack(first + step, step * 2, count / 2), n / count);
                return combine(combine(even, odd),
                               galois(combine(even, odd, true), count + 1, gk, ctx));
            };
        auto out = pack(0, 1, padded);
        for (uint32_t stride = n; stride > padded; stride >>= 1)
            out = combine(out, galois(out, stride + 1, gk, ctx));
        f.reference = out;
        std::ofstream o(argv[1], std::ios::binary);
        o.write("CHAMPUB1", 8);
        for (uint64_t x :
             {uint64_t(n), uint64_t(m), uint64_t(k), uint64_t(subRows), uint64_t(subCols),
              uint64_t(20), qp[0], qp[1], qp[2], uint64_t(f.inputs.size()),
              uint64_t(f.weights.size()), uint64_t(f.keys.size())})
            write64(o, x);
        for (auto x : f.secret.coefficients)
            write64(o, x + 1);
        for (auto &c : f.inputs)
            writect(o, c);
        for (auto &w : f.weights)
            writect(o, w);
        for (auto x : f.weightRowMap)
            write64(o, x);
        for (auto &key : f.keys) {
            write64(o, key.index);
            for (auto &t : key.terms)
                writect(o, t);
        }
        writect(o, f.reference);
        for (auto x : f.expected)
            write64(o, x);
        if (!o)
            throw std::runtime_error("write fixture");
        std::cout << "SEAL_REFERENCE_GENERATED N=" << n << " rows=" << m << " columns=" << k
                  << " subrows=" << subRows << " subcolumns=" << subCols << " input_tiles=" << cb
                  << " weight_tiles=" << rb * cb << " dataset="
                  << (layer ? "imported-layer" : zeroMatrix ? "zero-matrix"
                      : commonPrefix ? "dense64-prefix"
                                     : "boundary-pattern")
                  << "\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
