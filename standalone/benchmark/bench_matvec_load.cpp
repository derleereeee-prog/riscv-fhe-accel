// bench_matvec_load.cpp
//
// Phase 2 of the split MatVec benchmark: the MEASURED computation.
//
// Deserializes the context, keys, and input ciphertext produced by
// gen_matvec_data.cpp, then runs and times ONLY the BSGS MatVec kernel
// (EvalRotate + EvalMult(ct*pt) + EvalAdd). No KeyGen, no Gaussian sampling —
// so this runs in gem5 in minutes instead of hours.
//
// The BSGS kernel is identical to bench_matvec.cpp; only the setup differs
// (load from disk vs. generate in-process).

#include "common.h"

#include "ciphertext-ser.h"
#include "cryptocontext-ser.h"
#include "key/key-ser.h"
#include "scheme/ckksrns/ckksrns-ser.h"

#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    using namespace lbcrypto;

    const std::string dir = (argc > 1) ? argv[1] : "matvec_data";

    const int n     = BATCH_SIZE;
    const int baby  = (int)std::sqrt((double)n);
    const int giant = n / baby;

    std::cout << "bench_matvec_load: RING_DIM=" << RING_DIM
              << " n=" << n << " baby=" << baby << " giant=" << giant
              << " <- " << dir << std::endl;

    // ---- Deserialize context + keys + input (NOT timed) ----
    CryptoContext<DCRTPoly> cc;
    if (!Serial::DeserializeFromFile(dir + "/cc.bin", cc, SerType::BINARY)) {
        std::cerr << "ERROR deserializing cc\n"; return 1;
    }
    // Fresh context: clear any stale key maps before loading
    cc->ClearEvalMultKeys();
    cc->ClearEvalAutomorphismKeys();

    {
        std::ifstream f(dir + "/mult.bin", std::ios::binary);
        if (!cc->DeserializeEvalMultKey(f, SerType::BINARY)) {
            std::cerr << "ERROR deserializing mult key\n"; return 1;
        }
    }
    {
        std::ifstream f(dir + "/rot.bin", std::ios::binary);
        if (!cc->DeserializeEvalAutomorphismKey(f, SerType::BINARY)) {
            std::cerr << "ERROR deserializing rotation keys\n"; return 1;
        }
    }

    Ciphertext<DCRTPoly> ct;
    if (!Serial::DeserializeFromFile(dir + "/ct.bin", ct, SerType::BINARY)) {
        std::cerr << "ERROR deserializing ct\n"; return 1;
    }
    std::cout << "Deserialize done" << std::endl;

    // ---- Re-encode plaintext diagonals (cheap, deterministic, no Gaussian) ----
    // Same values as in the original bench_matvec; kept out of the timed region.
    std::vector<Plaintext> pt_diag(n);
    for (int d = 0; d < n; d++) {
        std::vector<double> v(n);
        for (int i = 0; i < n; i++)
            v[i] = ((i * 3 + d * 7 + 1) % 100) * 0.01;
        pt_diag[d] = cc->MakeCKKSPackedPlaintext(v);
    }
    std::cout << "Plaintext encode done" << std::endl;

    // ---- BSGS kernel (identical to bench_matvec.cpp) ----
    auto bsgs_matvec = [&]() {
        std::vector<Ciphertext<DCRTPoly>> ct_b(baby);
        ct_b[0] = ct;
        for (int j = 1; j < baby; j++)
            ct_b[j] = cc->EvalRotate(ct, j);

        Ciphertext<DCRTPoly> result;
        for (int g = 0; g < giant; g++) {
            Ciphertext<DCRTPoly> inner = cc->EvalMult(ct_b[0], pt_diag[g * baby]);
            for (int j = 1; j < baby; j++)
                cc->EvalAddInPlace(inner, cc->EvalMult(ct_b[j], pt_diag[g * baby + j]));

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

    // Measured region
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
