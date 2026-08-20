// bench_ntt_native.cpp
//
// Times OpenFHE's NTT (NativePoly::SetFormat) at a configurable ring dimension.
// Scalar build  (openfhe-install-clang18) -> OpenFHE's optimized native NTT.
// RVV build     (openfhe-install)         -> our injected vector KL/Pease NTT.
//
// Purpose: settle whether the vector NTT beats OpenFHE's OPTIMIZED native scalar
// NTT at N=4096 (claimed "2x") or not (~1x like N=1024). This is the integrated
// baseline — NOT the handwritten-naive-scalar control (bench_ntt_ref).
//
// Usage: bench_ntt_native [N]    (default 4096)

#include "openfhe.h"
#include <cstdio>
#include <cstdlib>

static inline uint64_t rdcycle() {
    uint64_t v; __asm__ volatile("rdcycle %0" : "=r"(v)); return v;
}

int main(int argc, char** argv) {
    using namespace lbcrypto;

    uint32_t N = (argc > 1) ? (uint32_t)atoi(argv[1]) : 4096;
    uint32_t m = 2 * N;

    NativeInteger modulus = FirstPrime<NativeInteger>(49, m);
    NativeInteger root    = RootOfUnity<NativeInteger>(m, modulus);
    auto params = std::make_shared<ILNativeParams>(m, modulus, root);

    printf("bench_ntt_native: N=%u  modulus=%llu\n",
           N, (unsigned long long)modulus.ConvertToInt());

    // Build a ring buffer of polys to avoid pathological cache reuse
    const int NPOLYS = 16;
    const int REPS   = 200;   // REPS fwd+inv pairs
    std::vector<NativePoly> polys;
    polys.reserve(NPOLYS);
    for (int p = 0; p < NPOLYS; p++) {
        NativePoly poly(params, Format::COEFFICIENT, true);
        for (uint32_t k = 0; k < N; k++)
            poly[k] = NativeInteger((k + p + 1) % modulus.ConvertToInt<uint64_t>());
        polys.push_back(poly);
    }

    // Warmup
    for (int p = 0; p < NPOLYS; p++) {
        polys[p].SetFormat(Format::EVALUATION);
        polys[p].SetFormat(Format::COEFFICIENT);
    }

    uint64_t t0 = rdcycle();
    for (int r = 0; r < REPS; r++) {
        NativePoly& poly = polys[r % NPOLYS];
        poly.SetFormat(Format::EVALUATION);   // forward NTT
        poly.SetFormat(Format::COEFFICIENT);  // inverse NTT
    }
    uint64_t total = rdcycle() - t0;

    printf("NTT(%u) fwd+inv: %d pairs  total=%llu  per-pair=%llu  per-NTT=%llu cyc\n",
           N, REPS,
           (unsigned long long)total,
           (unsigned long long)(total / REPS),
           (unsigned long long)(total / (2 * REPS)));
    printf("BENCH done\n");
    return 0;
}
