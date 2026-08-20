// gen_tfhe_data.cpp
//
// Phase 1 of the split TFHE benchmark: BTKeyGen + encryption (the slow part).
//
// BTKeyGen does Gaussian sampling for ~503 bootstrapping keys (STD128), which
// takes hours in gem5. Run this under qemu-user (functional emulation, minutes)
// and serialize the context + bootstrapping key + input ciphertexts to disk.
//
// bench_blindrotate_load.cpp then deserializes these in gem5 and times ONLY one
// EvalBinGate (a full gate bootstrap = 503 serial CMUX). No KeyGen in gem5.

#include "binfhecontext.h"
#include "binfhecontext-ser.h"

#include <fstream>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    using namespace lbcrypto;
    const std::string dir = (argc > 1) ? argv[1] : "tfhe_data";

    BinFHEContext cc;
    cc.GenerateBinFHEContext(STD128, GINX);
    std::cout << "GenerateBinFHEContext(STD128) done" << std::endl;

    auto sk = cc.KeyGen();
    cc.BTKeyGen(sk);                 // the expensive part (Gaussian sampling)
    std::cout << "BTKeyGen done" << std::endl;

    auto ct1 = cc.Encrypt(sk, 1);
    auto ct2 = cc.Encrypt(sk, 0);
    std::cout << "Encrypt done" << std::endl;

    bool ok = true;
    ok &= Serial::SerializeToFile(dir + "/cc.bin",    cc,                 SerType::BINARY);
    ok &= Serial::SerializeToFile(dir + "/bskey.bin", cc.GetRefreshKey(), SerType::BINARY);
    ok &= Serial::SerializeToFile(dir + "/kskey.bin", cc.GetSwitchKey(),  SerType::BINARY);
    ok &= Serial::SerializeToFile(dir + "/ct1.bin",   ct1,                SerType::BINARY);
    ok &= Serial::SerializeToFile(dir + "/ct2.bin",   ct2,                SerType::BINARY);
    if (!ok) { std::cerr << "ERROR serializing\n"; return 1; }

    std::cout << "Serialized cc/bskey/kskey/ct1/ct2 to " << dir << "/" << std::endl;
    std::cout << "GEN done" << std::endl;
    return 0;
}
