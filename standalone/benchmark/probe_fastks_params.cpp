#include "common.h"
#include "scheme/ckksrns/ckksrns-cryptoparameters.h"

#include <algorithm>
#include <cstdint>
#include <iostream>

static uint64_t poly_mac_mu(uint64_t q, uint32_t msb) {
    const uint32_t shift = 2 * msb + 3;
    if (shift >= 128)
        return 0;
    return static_cast<uint64_t>((static_cast<__uint128_t>(1) << shift) / q);
}

int main() {
    using namespace lbcrypto;

    CCParams<CryptoContextCKKSRNS> p;
    p.SetMultiplicativeDepth(MULT_DEPTH);
    p.SetScalingModSize(SCALE_MOD);
    p.SetBatchSize(BATCH_SIZE);
    p.SetRingDim(RING_DIM);
    p.SetSecurityLevel(HEStd_NotSet);

    auto cc = GenCryptoContext(p);
    auto params = std::dynamic_pointer_cast<CryptoParametersRNS>(cc->GetCryptoParameters());
    if (!params) {
        std::cerr << "CryptoParametersRNS cast failed\n";
        return 1;
    }

    const auto paramsQ = params->GetElementParams();
    const auto paramsP = params->GetParamsP();
    const size_t sizeQ = paramsQ->GetParams().size();
    const size_t sizeP = paramsP ? paramsP->GetParams().size() : 0;
    const uint32_t alpha = params->GetNumPerPartQ();
    const uint32_t maxParts = params->GetNumberOfQPartitions();
    const uint32_t digits = alpha ? std::min<uint32_t>((sizeQ + alpha - 1) / alpha, maxParts) : 0;

    std::cout << "FASTKS_PARAM_PROBE"
              << " ring_dim=" << paramsQ->GetRingDimension()
              << " scale_mod=" << SCALE_MOD
              << " mult_depth=" << MULT_DEPTH
              << " sizeQ=" << sizeQ
              << " sizeP=" << sizeP
              << " sizeQlP=" << sizeQ + sizeP
              << " alpha=" << alpha
              << " digits=" << digits << '\n';

    auto print_moduli = [](const char* label, const auto& crtParams) {
        if (!crtParams)
            return;
        for (size_t i = 0; i < crtParams->GetParams().size(); ++i) {
            const auto modulus = crtParams->GetParams()[i]->GetModulus();
            const uint64_t q = modulus.template ConvertToInt<uint64_t>();
            const uint32_t msb = modulus.GetMSB();
            std::cout << label << '[' << i << "] q=" << q
                      << " bits=" << msb
                      << " poly_mac_supported=" << (msb <= 58 ? "yes" : "no")
                      << " mu=" << poly_mac_mu(q, msb) << '\n';
        }
    };

    print_moduli("Q", paramsQ);
    print_moduli("P", paramsP);
    return 0;
}
