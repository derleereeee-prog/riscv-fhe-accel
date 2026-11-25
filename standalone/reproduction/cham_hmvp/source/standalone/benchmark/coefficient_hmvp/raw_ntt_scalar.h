#ifndef COEFFICIENT_HMVP_RAW_NTT_SCALAR_H
#define COEFFICIENT_HMVP_RAW_NTT_SCALAR_H

#include <cstdint>
#include <cstddef>
#include <vector>

namespace coefficient_hmvp {

// Exact negacyclic multiplication in Z_q[X]/(X^N+1).  N must be a power of
// two and 2N must divide q-1.  Inputs and output use canonical residues.
std::vector<uint64_t> NegacyclicMultiplyNttScalar(const std::vector<uint64_t>& lhs,
                                                  const std::vector<uint64_t>& rhs,
                                                  uint64_t modulus);

// Selected build backend.  RVV builds verify the entire returned polynomial
// against NegacyclicMultiplyNttScalar before releasing it to the caller.
std::vector<uint64_t> NegacyclicMultiplyNtt(const std::vector<uint64_t>& lhs,
                                            const std::vector<uint64_t>& rhs,
                                            uint64_t modulus);

// Experimental input-transform reuse. Forward output uses the same natural
// frequency order as the selected multiplication backend. The caller must bind
// cachedLhs to the unchanged lhs, N, modulus, and build backend. No table cache.
std::vector<uint64_t> NegacyclicForwardNtt(const std::vector<uint64_t>& input,
                                        uint64_t modulus);
std::vector<uint64_t> NegacyclicMultiplyNttCachedInput(
    const std::vector<uint64_t>& lhs, const std::vector<uint64_t>& rhs,
    uint64_t modulus, const std::vector<uint64_t>& cachedLhs);

// Complete transforms in the selected backend's natural frequency order.
std::vector<uint64_t> NttPointwiseProduct(const std::vector<uint64_t>& lhs,
    const std::vector<uint64_t>& rhs, uint64_t modulus);
std::vector<uint64_t> NegacyclicInverseNtt(const std::vector<uint64_t>& input,
    uint64_t modulus);

// Compute the same product and add it directly into destination.  The three
// vectors must have equal size and destination must not alias either operand.
void NegacyclicMultiplyNttAccumulate(const std::vector<uint64_t>& lhs,
                                     const std::vector<uint64_t>& rhs,
                                     uint64_t* destination, size_t count,
                                     uint64_t modulus);
const char* RawNttBackendName();
uint64_t RawNttRvvCalls();

}  // namespace coefficient_hmvp

#endif  // COEFFICIENT_HMVP_RAW_NTT_SCALAR_H
