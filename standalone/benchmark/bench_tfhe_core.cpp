// Benchmarks the TFHE BlindRotate hot path directly, bypassing BTKeyGen.
// Measures the per-AddToAccCGGI operations: NTT(N) and NTT-domain ModMul(N).
// STD128 params: N=1024, Q=2^27-prime, digitsG2=4, n=503.
// Each EvalBinGate(STD128): 503 iters × [2 INTT + 4 NTT + 12 ModMul] on N=1024 polys.
#include "binfhecontext.h"
#include <cstdio>
#include <vector>

static inline uint64_t rdcycle() {
    uint64_t v;
    __asm__ volatile("rdcycle %0" : "=r"(v));
    return v;
}

int main() {
    using namespace lbcrypto;

    printf("bench_tfhe_core: STD128 CGGI kernel ops, N=1024\n");

    // Set up the ring parameters (STD128: N=1024, Q~2^27, n=503).
    BinFHEContext cc;
    cc.GenerateBinFHEContext(STD128, GINX);

    // Pull out the ring polynomial parameters from the crypto context.
    auto& rgswParams = cc.GetParams()->GetRingGSWParams();
    auto  polyParams = rgswParams->GetPolyParams();
    uint32_t N       = rgswParams->GetN();          // 1024 for STD128
    NativeInteger Q  = rgswParams->GetQ();

    printf("Ring: N=%u, Q=%llu\n", N, (unsigned long long)Q.ConvertToInt());

    // ── Build test polynomials (deterministic, no Gaussian sampling) ─────────
    // Coefficients: fill with small values to avoid modular reduction issues.
    const int NPOLYS = 6;  // digitsG2=4 dct + 2 acc polys
    std::vector<NativePoly> polys(NPOLYS, NativePoly(polyParams, Format::COEFFICIENT, true));
    for (int p = 0; p < NPOLYS; p++)
        for (uint32_t k = 0; k < N; k++)
            polys[p][k] = NativeInteger((k + p + 1) % Q.ConvertToInt<uint64_t>());

    // Convert all to EVALUATION format (NTT) once so repeated ops start the same way.
    for (int p = 0; p < NPOLYS; p++)
        polys[p].SetFormat(Format::EVALUATION);

    // ── Benchmark 1: NTT(512) — forward + inverse ────────────────────────────
    // Mirrors: dct[i].SetFormat(EVALUATION) inside AddToAccCGGI (4×NTT per iter)
    //    and: ct[j].SetFormat(COEFFICIENT) at start of AddToAccCGGI (2×INTT per iter)
    const int N_NTTRUN = 503 * 6;  // 503 iterations × 6 NTTs per iteration (STD128)
    {
        // Prime the cache: one dummy round
        polys[0].SetFormat(Format::COEFFICIENT);
        polys[0].SetFormat(Format::EVALUATION);

        uint64_t t0 = rdcycle();
        for (int i = 0; i < N_NTTRUN; i++) {
            polys[i % NPOLYS].SetFormat(Format::COEFFICIENT);
            polys[i % NPOLYS].SetFormat(Format::EVALUATION);
        }
        uint64_t tntt = rdcycle() - t0;
        printf("BENCH NTT(512) fwd+inv total (%d pairs): %llu cyc  per-pair: %llu cyc\n",
               N_NTTRUN,
               (unsigned long long)tntt,
               (unsigned long long)(tntt / N_NTTRUN));
    }

    // ── Benchmark 2: ModMul(512) NTT-domain (Barrett VV) ─────────────────────
    // Mirrors: dct[i] * ev[i][j] inside AddToAccCGGI (12× ModMul per iteration)
    const int N_MULRUN = 503 * 12;
    {
        NativePoly acc(polyParams, Format::EVALUATION, true);

        uint64_t t0 = rdcycle();
        for (int i = 0; i < N_MULRUN; i++) {
            NativePoly tmp = polys[i % NPOLYS] * polys[(i + 1) % NPOLYS];
            acc += tmp;
        }
        uint64_t tmul = rdcycle() - t0;
        // Use acc to prevent dead-code elimination
        printf("BENCH ModMul(512) NTT-domain total (%d ops): %llu cyc  per-op: %llu cyc\n",
               N_MULRUN,
               (unsigned long long)tmul,
               (unsigned long long)(tmul / N_MULRUN));
        printf("  (acc[0]=%llu, suppresses DCE)\n",
               (unsigned long long)acc[0].ConvertToInt());
    }

    // ── Summary: extrapolate full EvalBinGate (STD128) ───────────────────────
    // Will be printed after both measurements complete; gem5 output is in order.
    printf("BENCH done — see per-op numbers above\n");

    return 0;
}
