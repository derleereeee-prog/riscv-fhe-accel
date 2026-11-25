#ifndef COEFFICIENT_HMVP_PUBLIC_CHAM_H
#define COEFFICIENT_HMVP_PUBLIC_CHAM_H
#include "raw_cham_hmvp.h"
#include <string>
namespace coefficient_hmvp {
// Fixed SEAL 3.7.2/CHAM v1.2.0 arithmetic, scaled ring sizes are explicitly
// process-validation configurations rather than the FPGA parameter identity.
struct PublicChamKey {
    uint32_t index{};
    std::vector<RawRnsCiphertext> terms;
#ifdef PUBLIC_CHAM_ALLOPT
    std::vector<RawRnsCiphertext> alloptTerms, alloptPrecon;
#endif
};
struct PublicChamFixture {
    QpToQParameters parameters;
    uint32_t rows{}, columns{}, subRows{}, subColumns{};
    uint32_t baseBits{};
    RawTernarySecretKey secret;
    std::vector<RawRnsCiphertext> inputs, weights;
    std::vector<uint32_t> weightRowMap;
    std::vector<PublicChamKey> keys;
    RawRnsCiphertext reference;
    std::vector<uint64_t> expected;
};
struct PublicChamNttPlan {
    uint32_t ringDimension{};
    bool fusedButterfly{};
    unsigned endpointMask{}; // bit 0: F3 inverse entry; bit 1: F4 forward entry; bit 2: F4 inverse exit
    std::vector<uint64_t> bitReverseBytes;
    uint64_t modulus{}, inverseN{}, inverseP{};
    std::vector<uint64_t> twist, inverseTwistAndN;
    std::vector<std::vector<uint64_t>> forwardTwiddles, inverseTwiddles;
#ifdef PUBLIC_CHAM_KERNEL_H4
    std::vector<uint64_t> h4Forward, h4ForwardPrecon, h4Inverse, h4InversePrecon;
#ifdef PUBLIC_CHAM_ALLOPT
    std::vector<std::vector<uint64_t>> alloptForward, alloptInverse;
    uint64_t alloptInverseNPrecon{}, alloptInversePPrecon{}, alloptReciprocal{};
#endif
#endif
};
struct PublicChamPrepared {
    PublicChamFixture fixture;
    std::vector<PublicChamKey> nttKeys;
    std::vector<PublicChamNttPlan> nttPlans;
    bool fusedPointwiseAccumulation{};
    unsigned wavefrontMode{}; // 0 canonical, 1 serial control, 2 schedule, 3 resident
    unsigned inverseModdownMode{}; // 0 canonical, 1 serial, 2 tile schedule, 3 resident
    unsigned packingScheduleMode{}; // 0 DFS; 1-9 prior; 10 serial block-ready; 11 leaf-ready worker
};
struct PublicChamStats {
#ifdef PUBLIC_CHAM_ALLOPT
    uint64_t alloptKeySwitches{}, alloptForward{}, alloptInverse{}, alloptM1Coefficients{}, alloptA2Coefficients{};
#endif
    uint64_t inputForward{}, weightForward{}, rowInverse{}, rowProducts{}, keyForwardOnline{},
        keySwitches{}, decompositionForward{}, keyProducts{}, keyInverse{}, keyModDown{},
        rowModDown{}, extraction{}, reductions{}, trace{};
    uint64_t materializedPointwiseProducts{}, fusedPointwiseProducts{};
    uint64_t wavefrontTowers{}, wavefrontFinalMaterializedWords{};
    uint64_t inverseModdownTowers{}, inverseModdownFinalMaterializedWords{};
    uint64_t onlineCycles{}, rowCycles{}, extractionCycles{}, packingCycles{}, otherCycles{};
    // Nested diagnostic windows; do not add them to the non-overlapping online stages.
    uint64_t rowModDownCycles{}, keyModDownCycles{}, keySwitchCycles{};
    uint64_t treeCycles{}, traceCycles{};
    uint64_t packingLevelBatches{};
    uint64_t packingEarlyReductions{}, packingEarlyBeforeLastBlock{};
    uint64_t packingWorkerOverlapCycles{}; // worker tree time overlapping unfinished row/extraction
    uint64_t packingSiblingPairs{};
    uint64_t packingParallelPairs{};
    uint64_t packingParallelMainCycles{}, packingParallelWorkerCycles{}, packingParallelOverlapCycles{};
    uint64_t keyTowerParallelCalls{}, keyTowerParallelOverlapCycles{};
    uint64_t keyTowerThreeWayCalls{}, keyTowerThreeWayOverlapCycles{};
    uint64_t keyTowerEarlyInverseCalls{};
};
PublicChamFixture ReadPublicChamFixture(const std::string &path);
PublicChamPrepared PreparePublicCham(const PublicChamFixture &fixture, bool fusedButterfly = false,
                                     bool fusedPointwiseAccumulation = false, unsigned endpointMask = 0,
                                     unsigned wavefrontMode = 0, unsigned inverseModdownMode = 0,
                                     unsigned packingScheduleMode = 0);
RawRnsCiphertext EvalPublicCham(const PublicChamPrepared &, PublicChamStats * = nullptr);
// key.terms must be the prepared NTT representation, never fixture coefficient data.
RawRnsCiphertext EvalPublicChamGalois(const RawRnsCiphertext &, const PublicChamKey &,
                                      const QpToQParameters &,
                                      const std::vector<PublicChamNttPlan> &,
                                      PublicChamStats * = nullptr,
                                      bool fusedPointwiseAccumulation = false, unsigned wavefrontMode = 0,
                                      unsigned inverseModdownMode = 0);
#ifdef PUBLIC_CHAM_ALLOPT
void PreparePublicChamAllOpt(PublicChamPrepared &);
RawRnsCiphertext EvalPublicChamAllOpt(const RawRnsCiphertext &, const PublicChamKey &,
    const QpToQParameters &, const std::vector<PublicChamNttPlan> &, PublicChamStats *);
extern bool publicChamAllOptVerifyNodes;
extern uint64_t publicChamAllOptVerifiedNodes;
#endif
} // namespace coefficient_hmvp
#endif
