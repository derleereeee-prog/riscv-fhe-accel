/* Small end-to-end CKKS ct*pt correctness smoke test. */
#include "common.h"
#include <algorithm>
#include <cmath>
#include <iostream>

int main() {
    using namespace lbcrypto;
    CCParams<CryptoContextCKKSRNS> p;
    p.SetMultiplicativeDepth(1);
    p.SetScalingModSize(40);
    p.SetBatchSize(8);
    p.SetRingDim(256);
    p.SetSecurityLevel(HEStd_NotSet);
    auto cc = GenCryptoContext(p);
    cc->Enable(PKE);
    cc->Enable(LEVELEDSHE);

    auto keys = cc->KeyGen();
    if (!keys.good()) {
        std::cerr << "KeyGen failed\n";
        return 2;
    }
    std::vector<double> x(8, 1.0), y(8, 0.5);
    auto pt = cc->MakeCKKSPackedPlaintext(x);
    auto ptd = cc->MakeCKKSPackedPlaintext(y);
    auto ct = cc->Encrypt(keys.publicKey, pt);
    auto result = cc->EvalMult(ct, ptd);

    Plaintext dec;
    cc->Decrypt(keys.secretKey, result, &dec);
    dec->SetLength(8);
    const auto& values = dec->GetRealPackedValue();
    double max_err = 0.0;
    for (double value : values)
        max_err = std::max(max_err, std::abs(value - 0.5));
    std::cout << "fused EvalMult smoke: values=" << values.size()
              << " max_err=" << max_err << "\n";
    return max_err < 1e-3 ? 0 : 4;
}
