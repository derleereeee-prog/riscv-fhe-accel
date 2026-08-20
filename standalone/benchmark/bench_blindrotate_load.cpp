// bench_blindrotate_load.cpp
//
// Phase 2 of the split TFHE benchmark: the MEASURED gate bootstrap.
//
// Deserializes context + bootstrapping key + input ciphertexts produced by
// gen_tfhe_data.cpp, loads the BTKey, and times EvalBinGate(AND) — a full TFHE
// gate bootstrap (503 serial CMUX, each with INTT/NTT/ModMul/SignedDecompose).
//
// This replaces the previous component-extrapolation of TFHE with a true
// end-to-end measurement (same idea as the split MatVec benchmark).

#include "binfhecontext.h"
#include "binfhecontext-ser.h"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>

static inline uint64_t rdcycle() {
    uint64_t v; __asm__ volatile("rdcycle %0" : "=r"(v)); return v;
}

int main(int argc, char** argv) {
    using namespace lbcrypto;
    const std::string dir = (argc > 1) ? argv[1] : "tfhe_data";

    BinFHEContext cc;
    if (!Serial::DeserializeFromFile(dir + "/cc.bin", cc, SerType::BINARY)) {
        std::cerr << "ERROR deserializing cc\n"; return 1; }

    RingGSWACCKey  bskey;
    LWESwitchingKey kskey;
    if (!Serial::DeserializeFromFile(dir + "/bskey.bin", bskey, SerType::BINARY)) {
        std::cerr << "ERROR deserializing bskey\n"; return 1; }
    if (!Serial::DeserializeFromFile(dir + "/kskey.bin", kskey, SerType::BINARY)) {
        std::cerr << "ERROR deserializing kskey\n"; return 1; }

    LWECiphertext ct1, ct2;
    if (!Serial::DeserializeFromFile(dir + "/ct1.bin", ct1, SerType::BINARY)) {
        std::cerr << "ERROR deserializing ct1\n"; return 1; }
    if (!Serial::DeserializeFromFile(dir + "/ct2.bin", ct2, SerType::BINARY)) {
        std::cerr << "ERROR deserializing ct2\n"; return 1; }

    // Reconstruct and load the bootstrapping key (Pkey unused for SYM_ENCRYPT)
    RingGSWBTKey btkey;
    btkey.BSkey = bskey;
    btkey.KSkey = kskey;
    cc.BTKeyLoad(btkey);
    std::cout << "Deserialize + BTKeyLoad done" << std::endl;

    // Warmup (also validates the key actually works)
    auto warm = cc.EvalBinGate(AND, ct1, ct2);
    (void)warm;
    std::cout << "Warmup gate done" << std::endl;

    const int REPS = 3;
    uint64_t best = std::numeric_limits<uint64_t>::max();
    for (int r = 0; r < REPS; r++) {
        uint64_t t0 = rdcycle();
        auto res    = cc.EvalBinGate(AND, ct1, ct2);
        uint64_t t1 = rdcycle();
        (void)res;
        if (t1 - t0 < best) best = t1 - t0;
    }

    std::cout << "BENCH TFHE gate bootstrap (EvalBinGate AND) cycles: " << best << std::endl;
    return 0;
}
