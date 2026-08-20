// Measures one TFHE gate bootstrap (AND gate) = one full BlindRotate.
// Uses TOY parameters for gem5 feasibility: n=64 LWE dim, N=512 ring dim.
// STD128 would require n=503 bootstrapping keys — BTKeyGen alone takes hours in gem5.
#include "binfhecontext.h"
#include <cstdio>

static inline uint64_t rdcycle() {
    uint64_t v;
    __asm__ volatile("rdcycle %0" : "=r"(v));
    return v;
}

int main() {
    using namespace lbcrypto;

    printf("bench_blindrotate: TOY CGGI, N=512, n=64\n");

    BinFHEContext cc;
    cc.GenerateBinFHEContext(TOY, GINX);

    auto sk = cc.KeyGen();
    printf("LWE KeyGen done\n");

    cc.BTKeyGen(sk);
    printf("BTKeyGen done (64 bootstrapping keys)\n");

    // Encrypt two single bits
    auto ct1 = cc.Encrypt(sk, 1, SMALL_DIM);
    auto ct2 = cc.Encrypt(sk, 0, SMALL_DIM);

    // Warm-up: 1 gate eval, not measured
    auto ctWarm = cc.EvalBinGate(AND, ct1, ct2);
    printf("Warmup done\n");

    // Measurement: N_RUNS gate evaluations
    const int N_RUNS = 3;
    uint64_t t0 = rdcycle();
    for (int i = 0; i < N_RUNS; i++) {
        auto ctResult = cc.EvalBinGate(AND, ct1, ct2);
        (void)ctResult;
    }
    uint64_t elapsed = rdcycle() - t0;

    printf("BENCH EvalBinGate(AND) cycles: %llu  (avg over %d runs)\n",
           (unsigned long long)(elapsed / N_RUNS), N_RUNS);

    // Correctness check
    LWEPlaintext result;
    cc.Decrypt(sk, ctWarm, &result);
    printf("Correctness: 1 AND 0 = %d (expected 0)\n", (int)result);

    return 0;
}
