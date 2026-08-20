// gen_matvec_data.cpp
//
// Phase 1 of the split MatVec benchmark: KEY GENERATION + ENCRYPTION.
//
// This program runs the expensive, Gaussian-sampling-heavy setup (KeyGen,
// EvalMultKeyGen, EvalRotateKeyGen, Encrypt) that is NOT part of the measured
// homomorphic computation. It is meant to run on a fast host (native x86, or
// the RISC-V binary under qemu-user) — NOT inside gem5, where Gaussian sampling
// would take hours.
//
// All artifacts needed by the measured MatVec kernel are serialized to disk:
//   cc.bin    — CryptoContext
//   mult.bin  — relinearization (EvalMult) key
//   rot.bin   — rotation (EvalAutomorphism) keys
//   ct.bin    — encrypted input vector
//
// bench_matvec_load.cpp then deserializes these inside gem5 and times only the
// BSGS MatVec computation (EvalRotate + EvalMult(ct*pt) + EvalAdd).
//
// Serialization is portable across architectures (Cereal, value-based), so
// x86-generated data deserializes correctly on RISC-V, provided both builds use
// the same MATHBACKEND and OpenFHE version.

#include "common.h"

#include "ciphertext-ser.h"
#include "cryptocontext-ser.h"
#include "key/key-ser.h"
#include "scheme/ckksrns/ckksrns-ser.h"

#include <cmath>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    using namespace lbcrypto;

    const std::string dir = (argc > 1) ? argv[1] : "matvec_data";

    const int n     = BATCH_SIZE;
    const int baby  = (int)std::sqrt((double)n);   // 8
    const int giant = n / baby;                    // 8

    std::cout << "gen_matvec_data: RING_DIM=" << RING_DIM
              << " n=" << n << " baby=" << baby << " giant=" << giant
              << " -> " << dir << std::endl;

    // ---- Context + keys (the slow part we keep OUT of gem5) ----
    KeyPair<DCRTPoly> keys;
    auto cc = make_context(keys);            // GenCryptoContext + KeyGen

    cc->EvalMultKeyGen(keys.secretKey);      // relinearization key

    std::vector<int32_t> rot_idx;
    for (int j = 1; j < baby;  j++) rot_idx.push_back(j);
    for (int g = 1; g < giant; g++) rot_idx.push_back(g * baby);
    cc->EvalRotateKeyGen(keys.secretKey, rot_idx);  // 14 rotation keys
    std::cout << "Keys done" << std::endl;

    // ---- Encrypt input vector ----
    std::vector<double> x(n, 1.0 / n);
    auto ct = cc->Encrypt(keys.publicKey, cc->MakeCKKSPackedPlaintext(x));
    std::cout << "Encrypt done" << std::endl;

    // ---- Serialize everything the measured kernel needs ----
    if (!Serial::SerializeToFile(dir + "/cc.bin", cc, SerType::BINARY)) {
        std::cerr << "ERROR serializing cc\n"; return 1;
    }

    {
        std::ofstream f(dir + "/mult.bin", std::ios::binary);
        if (!cc->SerializeEvalMultKey(f, SerType::BINARY)) {
            std::cerr << "ERROR serializing mult key\n"; return 1;
        }
    }
    {
        std::ofstream f(dir + "/rot.bin", std::ios::binary);
        if (!cc->SerializeEvalAutomorphismKey(f, SerType::BINARY)) {
            std::cerr << "ERROR serializing rotation keys\n"; return 1;
        }
    }
    if (!Serial::SerializeToFile(dir + "/ct.bin", ct, SerType::BINARY)) {
        std::cerr << "ERROR serializing ct\n"; return 1;
    }

    std::cout << "Serialized cc/mult/rot/ct to " << dir << "/" << std::endl;
    std::cout << "GEN done" << std::endl;
    return 0;
}
