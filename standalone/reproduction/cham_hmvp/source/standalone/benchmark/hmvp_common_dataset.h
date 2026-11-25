#ifndef HMVP_COMMON_DATASET_H
#define HMVP_COMMON_DATASET_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hmvp_common {

constexpr size_t kHmvpRows = 64;
constexpr size_t kHmvpColumns = 64;
constexpr uint64_t kDenseSeed = 0x20260912ULL;  // fixed contract seed: 2026-09-12

struct Dataset {
    std::vector<int64_t> input;
    std::vector<std::vector<int64_t>> matrix;
    std::vector<int64_t> reference;
};

// These entry points are compiled once for rv64gc and linked into both
// release binaries.  Dataset construction and admission are setup-only; the
// online BSGS code never calls them after full_start.
Dataset BuildDataset(bool structured);
uint64_t ScalarGateFingerprint(const Dataset& dataset, bool referenceOnly);

inline uint64_t NextRandom(uint64_t* state) {
    *state ^= *state >> 12;
    *state ^= *state << 25;
    *state ^= *state >> 27;
    return *state * 2685821657736338717ULL;
}

inline std::vector<int64_t> Reference(const std::vector<int64_t>& input,
                                      const std::vector<std::vector<int64_t>>& matrix) {
    std::vector<int64_t> output(matrix.size());
    for (size_t row = 0; row < matrix.size(); ++row) {
        __int128 sum = 0;
        for (size_t column = 0; column < input.size(); ++column)
            sum += static_cast<__int128>(input[column]) * matrix[row][column];
        output[row] = static_cast<int64_t>(sum);
    }
    return output;
}

inline Dataset DenseRandom64x64() {
    Dataset dataset;
    dataset.input.resize(kHmvpColumns);
    dataset.matrix.assign(kHmvpRows, std::vector<int64_t>(kHmvpColumns));
    uint64_t state = kDenseSeed;
    for (auto& value : dataset.input)
        value = static_cast<int64_t>(NextRandom(&state) % 63) - 31;
    for (auto& row : dataset.matrix) {
        for (auto& value : row)
            value = static_cast<int64_t>(NextRandom(&state) % 63) - 31;
    }
    dataset.reference = Reference(dataset.input, dataset.matrix);
    return dataset;
}

inline Dataset StructuredBoundary64x64() {
    constexpr std::array<int64_t, 5> values{-31, -1, 0, 1, 31};
    Dataset dataset;
    dataset.input.resize(kHmvpColumns);
    dataset.matrix.assign(kHmvpRows, std::vector<int64_t>(kHmvpColumns));
    for (size_t column = 0; column < kHmvpColumns; ++column)
        dataset.input[column] = values[column % values.size()];
    for (size_t row = 0; row < kHmvpRows; ++row) {
        for (size_t column = 0; column < kHmvpColumns; ++column)
            dataset.matrix[row][column] = values[(row * 3 + column * 2) % values.size()];
    }
    dataset.reference = Reference(dataset.input, dataset.matrix);
    return dataset;
}

inline uint64_t Fingerprint(const Dataset& dataset, bool referenceOnly) {
    uint64_t hash = 1469598103934665603ULL;
    const auto add = [&hash](int64_t value) {
        hash ^= static_cast<uint64_t>(value);
        hash *= 1099511628211ULL;
    };
    if (!referenceOnly) {
        for (int64_t value : dataset.input) add(value);
        for (const auto& row : dataset.matrix)
            for (int64_t value : row) add(value);
    }
    for (int64_t value : dataset.reference) add(value);
    return hash;
}

// Gem5's current RV64 O3 path does not reproduce the 64-bit multiplication
// used by the legacy FNV identifier.  Keep Fingerprint() as the frozen
// contract identifier, and use this multiplication-free checksum only for
// in-guest dataset admission before online timing.
__attribute__((noinline)) inline uint64_t GateFingerprint(const Dataset& dataset,
                                                          bool referenceOnly) {
    uint64_t hash = 0x9e3779b97f4a7c15ULL;
    const auto add = [&hash](int64_t value) {
        hash += static_cast<uint64_t>(value) + 0x517cc1b727220a95ULL;
        hash = (hash << 17) | (hash >> (64 - 17));
        hash ^= hash >> 23;
    };
    if (!referenceOnly) {
#pragma clang loop vectorize(disable) interleave(disable)
        for (int64_t value : dataset.input) add(value);
#pragma clang loop vectorize(disable) interleave(disable)
        for (const auto& row : dataset.matrix)
#pragma clang loop vectorize(disable) interleave(disable)
            for (int64_t value : row) add(value);
    }
#pragma clang loop vectorize(disable) interleave(disable)
    for (int64_t value : dataset.reference) add(value);
    return hash;
}

}  // namespace hmvp_common

#endif  // HMVP_COMMON_DATASET_H
