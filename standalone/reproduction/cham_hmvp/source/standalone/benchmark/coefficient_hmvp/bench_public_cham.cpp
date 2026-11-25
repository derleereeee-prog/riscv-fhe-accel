#include "public_cham.h"
#ifdef PUBLIC_CHAM_RANGE_REDUCTION
#include "public_cham_range_reduction.h"
#endif
#include "raw_ntt_scalar.h"
#include "public_cham_kernel4_adapter.h"
#ifdef PUBLIC_CHAM_KERNEL_A2
#include "raw_qp_rescale_rvv.h"
#endif
#include <iostream>
#include <stdexcept>
using namespace coefficient_hmvp;
int main(int argc, char **argv) {
    try {
        if (argc < 2 || argc > 9)
            throw std::invalid_argument(
                "usage: public_cham fixture [verify|measure] [materialized|fused] [off|direct] [endpoint-mask:0..7] [wavefront:0..3] [inverse-moddown:0..3] [packing-schedule:0..11]");
        std::string mode = argc >= 3 ? argv[2] : "verify";
        if (mode != "verify" && mode != "measure")
            throw std::invalid_argument("mode");
        std::string stage = argc >= 4 ? argv[3] : "materialized";
        if (stage != "materialized" && stage != "fused")
            throw std::invalid_argument("NTT stage mode");
#ifndef COEFFICIENT_HMVP_USE_RVV_RAW_NTT
        if (stage == "fused")
            throw std::invalid_argument("F1 requires RVV");
#endif
        std::string accumulation = argc >= 5 ? argv[4] : "off";
        if (accumulation != "off" && accumulation != "direct")
            throw std::invalid_argument("F2 mode");
        unsigned endpoints = 0;
        if (argc >= 6) {
            std::string mask = argv[5];
            if (mask.size() != 1 || mask[0] < '0' || mask[0] > '7') throw std::invalid_argument("endpoint mask");
            endpoints = mask[0] - '0';
        }
        unsigned wavefront = 0;
        if (argc >= 7) {
            std::string wf = argv[6];
            if (wf.size() != 1 || wf[0] < '0' || wf[0] > '3') throw std::invalid_argument("wavefront mode");
            wavefront = wf[0] - '0';
        }
        unsigned inverseModdown = 0;
        if (argc >= 8) {
            std::string candidate = argv[7];
            if (candidate.size() != 1 || candidate[0] < '0' || candidate[0] > '3')
                throw std::invalid_argument("inverse/moddown mode");
            inverseModdown = candidate[0] - '0';
        }
        unsigned packingSchedule = 0;
        if (argc == 9) {
            std::string candidate = argv[8];
            if (candidate != "10" && candidate != "11" &&
                (candidate.size() != 1 || candidate[0] < '0' || candidate[0] > '9'))
                throw std::invalid_argument("packing schedule mode");
            packingSchedule = candidate == "10" ? 10 : candidate == "11" ? 11 : candidate[0] - '0';
        }
        auto f = ReadPublicChamFixture(argv[1]);
        if (f.parameters.ringDimension > 4096)
            throw std::invalid_argument("N4096 maximum admission");
#ifdef PUBLIC_CHAM_ALLOPT
        publicChamAllOptVerifyNodes = mode == "verify";
        uint64_t setupStart; asm volatile("rdcycle %0" : "=r"(setupStart) :: "memory");
#endif
        auto prepared = PreparePublicCham(f, stage == "fused", accumulation == "direct", endpoints,
                                          wavefront, inverseModdown, packingSchedule);
#ifdef PUBLIC_CHAM_ALLOPT
        uint64_t setupEnd; asm volatile("rdcycle %0" : "=r"(setupEnd) :: "memory");
#endif
        PublicChamStats s;
        auto out = EvalPublicCham(prepared, &s);
#ifdef PUBLIC_CHAM_RANGE_REDUCTION
        const auto rangeStats = PublicChamRangeCounters();
#endif
        bool cipher = out.coefficients == f.reference.coefficients;
        bool decoded = true;
        uint32_t padded = 1;
        while (padded < f.rows)
            padded *= 2;
        uint32_t stride = f.parameters.ringDimension / padded;
        uint64_t trace = 0;
        for (uint32_t x = f.parameters.ringDimension; x > padded; x >>= 1)
            trace++;
        uint64_t packingLevels = 0;
        for (uint32_t x = padded; x > 1; x >>= 1)
            packingLevels++;
        uint64_t siblingPairs = 0;
        for (uint32_t x = padded / 2; x > 0; x >>= 1)
            siblingPairs += x / 2;
        uint64_t ks = padded - 1 + trace, blocks = f.weights.size() / f.inputs.size();
        bool counters =
            s.inputForward == 6 * f.inputs.size() && s.weightForward == 3 * f.weights.size() &&
            s.rowProducts == f.weights.size() && s.rowInverse == 6 * blocks &&
            s.rowModDown == blocks && s.extraction == padded && s.keySwitches == ks &&
            s.decompositionForward == 6 * ks && s.keyProducts == 12 * ks &&
            s.keyInverse == 6 * ks && s.keyModDown == ks && s.keyForwardOnline == 0 &&
            s.reductions == padded - 1 && s.trace == trace &&
            s.onlineCycles == s.rowCycles + s.extractionCycles + s.packingCycles + s.otherCycles &&
            s.rowModDownCycles <= s.rowCycles && s.keyModDownCycles <= s.keySwitchCycles;
        if (packingSchedule == 11)
            counters &= s.packingWorkerOverlapCycles <= s.treeCycles &&
                        s.treeCycles <= s.onlineCycles && s.keySwitchCycles <= s.onlineCycles;
        else
            counters &= s.keySwitchCycles <= s.packingCycles &&
                        s.treeCycles + s.traceCycles <= s.packingCycles &&
                        s.packingWorkerOverlapCycles == 0;
        counters &= s.packingLevelBatches ==
                    ((packingSchedule >= 1 && packingSchedule <= 3) || packingSchedule == 5 ||
                     packingSchedule == 8 || packingSchedule == 9
                         ? packingLevels : 0);
        counters &= s.packingEarlyReductions == (packingSchedule >= 10 ? padded - 1 : 0) &&
                    s.packingEarlyBeforeLastBlock <= s.packingEarlyReductions;
        counters &= s.packingSiblingPairs == (packingSchedule == 2 || packingSchedule == 3 ||
                                               packingSchedule == 5 || packingSchedule == 8 ||
                                               packingSchedule == 9
                                                   ? siblingPairs : 0);
        counters &= s.packingParallelPairs == (packingSchedule == 3 || packingSchedule == 5 ||
                                                packingSchedule == 8 || packingSchedule == 9 ? siblingPairs : 0);
        counters &= s.keyTowerParallelCalls ==
                    (packingSchedule >= 4 && packingSchedule <= 9 ? ks : 0);
        counters &= s.keyTowerThreeWayCalls ==
                    (packingSchedule == 6 || packingSchedule == 7 || packingSchedule == 9 ? ks : 0);
        counters &= s.keyTowerEarlyInverseCalls ==
                    (packingSchedule == 7 || packingSchedule == 8 || packingSchedule == 9 ? ks : 0);
        counters &= (packingSchedule >= 4 && packingSchedule <= 9) ||
                    s.keyTowerParallelOverlapCycles == 0;
        counters &= packingSchedule == 6 || packingSchedule == 7 || packingSchedule == 9 ||
                    s.keyTowerThreeWayOverlapCycles == 0;
        counters &= ((packingSchedule == 3 || packingSchedule == 5 || packingSchedule == 8 ||
                      packingSchedule == 9) && siblingPairs > 0)
                        ? s.packingParallelMainCycles > 0 && s.packingParallelWorkerCycles > 0
                        : s.packingParallelMainCycles == 0 && s.packingParallelWorkerCycles == 0 &&
                              s.packingParallelOverlapCycles == 0;
        const auto products = 12 * ks + 6 * f.weights.size();
        counters &= s.materializedPointwiseProducts == (accumulation == "off" ? products : 0) &&
                    s.fusedPointwiseProducts == (accumulation == "direct" ? products : 0);
        counters &= s.wavefrontTowers == (wavefront ? 3 * ks : 0) &&
                    s.wavefrontFinalMaterializedWords == ((wavefront == 1 || wavefront == 2) ? 3 * ks * f.parameters.ringDimension : 0);
        counters &= s.inverseModdownTowers == (inverseModdown ? 4 * ks : 0) &&
                    s.inverseModdownFinalMaterializedWords ==
                        ((inverseModdown == 1 || inverseModdown == 2) ? 4 * ks * f.parameters.ringDimension : 0);
#ifdef PUBLIC_CHAM_ALLOPT
        counters &= s.alloptKeySwitches == ks && s.alloptForward == 6*ks &&
            s.alloptInverse == 6*ks && s.alloptM1Coefficients == 12*ks*f.parameters.ringDimension &&
            s.alloptA2Coefficients == 4*ks*f.parameters.ringDimension;
#endif
        bool repeat = true;
        if (mode == "verify") {
            auto old = prepared.nttKeys;
            auto oldWavefront = prepared.wavefrontMode;
            auto oldInverseModdown = prepared.inverseModdownMode;
            auto oldPackingSchedule = prepared.packingScheduleMode;
            auto plans = prepared.nttPlans;
            for (unsigned j = 0; j < 2; j++) {
                PublicChamStats other;
                auto again = EvalPublicCham(prepared, &other);
                repeat &=
                    again.coefficients == out.coefficients && other.keyProducts == s.keyProducts;
            }
            repeat &= oldWavefront == prepared.wavefrontMode;
            repeat &= oldInverseModdown == prepared.inverseModdownMode;
            repeat &= oldPackingSchedule == prepared.packingScheduleMode;
#ifdef PUBLIC_CHAM_ALLOPT
            for (size_t j=0;j<old.size();++j)for(size_t t=0;t<2;++t) {
                repeat &= old[j].alloptTerms[t].coefficients == prepared.nttKeys[j].alloptTerms[t].coefficients;
                repeat &= old[j].alloptPrecon[t].coefficients == prepared.nttKeys[j].alloptPrecon[t].coefficients;
            }
#endif
            for (size_t j = 0; j < old.size(); j++)
                for (size_t t = 0; t < 2; t++)
                    repeat &=
                        old[j].terms[t].coefficients == prepared.nttKeys[j].terms[t].coefficients;
            for (size_t j = 0; j < plans.size(); ++j) {
                const auto &a = plans[j];
                const auto &b = prepared.nttPlans[j];
#ifdef PUBLIC_CHAM_ALLOPT
                repeat &= a.alloptForward==b.alloptForward && a.alloptInverse==b.alloptInverse &&
                    a.alloptInverseNPrecon==b.alloptInverseNPrecon && a.alloptInversePPrecon==b.alloptInversePPrecon &&
                    a.alloptReciprocal==b.alloptReciprocal;
#endif
                repeat &= a.ringDimension == b.ringDimension && a.modulus == b.modulus &&
                          a.endpointMask == b.endpointMask && a.bitReverseBytes == b.bitReverseBytes &&
                          a.fusedButterfly == b.fusedButterfly && a.inverseN == b.inverseN &&
                          a.inverseP == b.inverseP && a.twist == b.twist &&
                          a.inverseTwistAndN == b.inverseTwistAndN &&
                          a.forwardTwiddles == b.forwardTwiddles &&
                          a.inverseTwiddles == b.inverseTwiddles;
            }
        }
        uint64_t fingerprint = 1469598103934665603ULL;
        for (auto x : out.coefficients) {
            fingerprint ^= x;
            fingerprint *= 1099511628211ULL;
        }
        for (uint32_t i = 0; i < f.parameters.ringDimension; i++) {
            auto value = DecodeChamQResidues(DecryptRawRlweCoefficient(out, f.secret, i),
                                             f.baseBits, f.parameters);
            auto expected = i % stride == 0 && i / stride < f.rows ? f.expected[i / stride] : 0;
            if (value != expected) {
                std::cerr << "decode mismatch coefficient=" << i << " actual=" << value
                          << " expected=" << expected << "\n";
                decoded = false;
            }
        }
        std::cout << "PUBLIC_CHAM_VERSION=1.2.0\nSEAL_REFERENCE_VERSION=3.7.2\nSECURITY=NO_"
                     "SECURITY_ALIGNMENT\nN="
                  << f.parameters.ringDimension << "\nrows=" << f.rows << "\ncolumns=" << f.columns
#ifdef COEFFICIENT_HMVP_PAPER_NTT_ONLY
                  << "\nbackend=ntt-only\nNTT_STAGE=" << stage
#else
                  << "\nbackend=" << RawNttBackendName() << "\nNTT_STAGE=" << stage
#endif
                  << "\nWAVEFRONT_MODE=" << wavefront
                  << "\nINVERSE_MODDOWN_MODE=" << inverseModdown
                  << "\nPACKING_SCHEDULE_MODE=" << packingSchedule
                  << "\nENDPOINT_MASK=" << endpoints
                  << "\nPOINTWISE_ACCUMULATION=" << accumulation
                  << "\nEXACT_SEAL_CIPHERTEXT=" << (cipher ? "PASS" : "FAIL")
                  << "\nALL_DECODED_COEFFICIENTS=" << (decoded ? "PASS" : "FAIL") << "\n";
#define PRINT(x) std::cout << #x << "=" << s.x << "\n"
        std::cout << "MODE=" << mode << "\nPLAN_OBSERVED_COUNTS=" << (counters ? "PASS" : "FAIL")
                  << "\nREPEAT_IMMUTABLE_PREPARED="
                  << (mode == "measure" ? "NOT_RUN"
                      : repeat          ? "PASS"
                                        : "FAIL")
                  << "\nOUTPUT_FINGERPRINT=" << fingerprint << "\n";
#ifdef PUBLIC_CHAM_ALLOPT
        std::cout << "ALLOPT_BACKEND=paired_shoup_resident_v1\nALLOPT_N=" << f.parameters.ringDimension
                  << "\nALLOPT_SETUP_CYCLES=" << setupEnd-setupStart
                  << "\nALLOPT_VERIFIED_NODES=" << publicChamAllOptVerifiedNodes
                  << "\nALLOPT_KEY_MODDOWN_WINDOW=FUSED_IN_KEYSWITCH\nALLOPT_NODE_ORACLE=" << (mode=="verify" ? "PASS" : "NOT_RUN") << "\n";
        PRINT(alloptKeySwitches); PRINT(alloptForward); PRINT(alloptInverse);
        PRINT(alloptM1Coefficients); PRINT(alloptA2Coefficients);
#endif
        PRINT(materializedPointwiseProducts);
        PRINT(fusedPointwiseProducts);
        PRINT(wavefrontTowers);
        PRINT(wavefrontFinalMaterializedWords);
        PRINT(inverseModdownTowers);
        PRINT(inverseModdownFinalMaterializedWords);
#ifdef PUBLIC_CHAM_RANGE_REDUCTION
        std::cout << "RANGE_REDUCTION=canonical_range\n"
                  << "RANGE_IDENTITY_COEFFICIENTS=" << rangeStats.identityCoefficients << '\n'
                  << "RANGE_SUBTRACT_COEFFICIENTS=" << rangeStats.subtractCoefficients << '\n'
                  << "RANGE_GENERIC_COEFFICIENTS=" << rangeStats.genericCoefficients << '\n';
#endif
#ifdef PUBLIC_CHAM_KERNEL_H4
        std::cout << "H4_IMPORTED_CALLS=" << public_cham_h4_calls() << '\n';
#endif
#ifdef PUBLIC_CHAM_KERNEL_PRIV
        std::cout << "PRIV_IMPORTED_CALLS=" << public_cham_priv_calls() << '\n';
#endif
#ifdef PUBLIC_CHAM_KERNEL_A2
        std::cout << "A2_IMPORTED_CALLS=" << coefficient_hmvp_raw_qp_to_q_rvv_calls() << '\n';
#endif
#ifdef PUBLIC_CHAM_KERNEL_M1
        std::cout << "M1_IMPORTED_CALLS=" << public_cham_m1_calls() << '\n';
#endif
        PRINT(inputForward);
        PRINT(weightForward);
        PRINT(rowInverse);
        PRINT(rowProducts);
        PRINT(keyForwardOnline);
        PRINT(keySwitches);
        PRINT(decompositionForward);
        PRINT(keyProducts);
        PRINT(keyInverse);
        PRINT(keyModDown);
        PRINT(rowModDown);
        PRINT(extraction);
        PRINT(reductions);
        PRINT(trace);
        PRINT(onlineCycles);
        PRINT(rowCycles);
        PRINT(extractionCycles);
        PRINT(packingCycles);
        PRINT(otherCycles);
        PRINT(rowModDownCycles);
        PRINT(keyModDownCycles);
        PRINT(keySwitchCycles);
        PRINT(treeCycles);
        PRINT(traceCycles);
        PRINT(packingLevelBatches);
        PRINT(packingEarlyReductions);
        PRINT(packingEarlyBeforeLastBlock);
        PRINT(packingWorkerOverlapCycles);
        PRINT(packingSiblingPairs);
        PRINT(packingParallelPairs);
        PRINT(packingParallelMainCycles);
        PRINT(packingParallelWorkerCycles);
        PRINT(packingParallelOverlapCycles);
        PRINT(keyTowerParallelCalls);
        PRINT(keyTowerParallelOverlapCycles);
        PRINT(keyTowerThreeWayCalls);
        PRINT(keyTowerThreeWayOverlapCycles);
        PRINT(keyTowerEarlyInverseCalls);
        return cipher && decoded && counters && repeat ? 0 : 1;
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
