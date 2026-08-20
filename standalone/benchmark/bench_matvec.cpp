// BSGS CKKS matrix-vector multiplication benchmark.
//
// Encodes an n×n plaintext matrix as diagonals, encrypts an input vector,
// and measures the BSGS execution: baby EvalRotate + EvalMult(ct×pt) + giant
// EvalRotate + EvalAdd.  Key generation and plaintext encoding are excluded
// from the timed region.
//
// Parameters (compile-time, from common.h):
//   RING_DIM  = 4096
//   BATCH_SIZE = n = 64  →  baby_steps = 8, giant_steps = 8
//
// Per MatVec:
//   (baby-1)  baby  EvalRotate   =  7
//   (giant-1) giant EvalRotate   =  7
//   n         EvalMult(ct × pt)  = 64   [no keyswitch, much cheaper than ct×ct]
//   n-1       EvalAddInPlace     = 63

#include "common.h"
#include <cmath>
#include <iostream>
#include <vector>
#include <limits>

int main() {
    using namespace lbcrypto;

    const int n     = BATCH_SIZE;
    const int baby  = (int)std::sqrt((double)n);   // 8
    const int giant = n / baby;                    // 8

    std::cout << "bench_matvec: RING_DIM=" << RING_DIM
              << " n=" << n << " baby=" << baby << " giant=" << giant
              << std::endl;

    KeyPair<DCRTPoly> keys;
    auto cc = make_context(keys);

    cc->EvalMultKeyGen(keys.secretKey);

    // Rotation keys: baby steps {1..baby-1} and giant steps {baby, 2*baby, ...}
    std::vector<int32_t> rot_idx;
    for (int j = 1; j < baby;  j++) rot_idx.push_back(j);
    for (int g = 1; g < giant; g++) rot_idx.push_back(g * baby);
    cc->EvalRotateKeyGen(keys.secretKey, rot_idx);
    std::cout << "Keys done" << std::endl;

    // Encode n plaintext diagonals (random-ish values, correctness irrelevant)
    std::vector<Plaintext> pt_diag(n);
    for (int d = 0; d < n; d++) {
        std::vector<double> v(n);
        for (int i = 0; i < n; i++)
            v[i] = ((i * 3 + d * 7 + 1) % 100) * 0.01;
        pt_diag[d] = cc->MakeCKKSPackedPlaintext(v);
    }

    // Encrypt input vector
    std::vector<double> x(n, 1.0 / n);
    auto ct = cc->Encrypt(keys.publicKey, cc->MakeCKKSPackedPlaintext(x));
    std::cout << "Encrypt done" << std::endl;

    // ── BSGS kernel ──────────────────────────────────────────────────────────
    auto bsgs_matvec = [&]() {
        // Baby-step rotations
        std::vector<Ciphertext<DCRTPoly>> ct_b(baby);
        ct_b[0] = ct;
        for (int j = 1; j < baby; j++)
            ct_b[j] = cc->EvalRotate(ct, j);

        Ciphertext<DCRTPoly> result;
        for (int g = 0; g < giant; g++) {
            // Inner accumulation over baby steps
            Ciphertext<DCRTPoly> inner = cc->EvalMult(ct_b[0], pt_diag[g * baby]);
            for (int j = 1; j < baby; j++)
                cc->EvalAddInPlace(inner, cc->EvalMult(ct_b[j], pt_diag[g * baby + j]));

            // Giant-step accumulation
            if (g == 0) {
                result = inner;
            } else {
                cc->EvalAddInPlace(result, cc->EvalRotate(inner, g * baby));
            }
        }
        return result;
    };

    // Warmup
    auto warmup = bsgs_matvec();
    (void)warmup;
    std::cout << "Warmup done" << std::endl;

    // Benchmark
    const int REPS = 3;
    uint64_t best = std::numeric_limits<uint64_t>::max();
    for (int r = 0; r < REPS; r++) {
        uint64_t t0 = rdcycle();
        auto res    = bsgs_matvec();
        uint64_t t1 = rdcycle();
        (void)res;
        if (t1 - t0 < best) best = t1 - t0;
    }

    std::cout << "BENCH MatVec-" << n << " cycles: " << best << std::endl;
    std::cout << "  ops: " << (baby - 1) << " baby EvalRot + "
              << (giant - 1) << " giant EvalRot + "
              << n << " EvalMult(ct*pt) + "
              << (n - 1) << " EvalAdd" << std::endl;

    return 0;
}
