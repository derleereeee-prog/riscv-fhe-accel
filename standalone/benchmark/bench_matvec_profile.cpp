// Phase-aware profile of the exact BSGS MatVec-64 computation used by
// bench_matvec_load.cpp.  Setup/key generation remains outside gem5 exactly as
// in the split benchmark; only the server-side homomorphic computation is
// profiled here.

#include "common.h"
#include "profile_counters.h"

#include "ciphertext-ser.h"
#include "cryptocontext-ser.h"
#include "key/key-ser.h"
#include "scheme/ckksrns/ckksrns-ser.h"

#include <cstdio>
#include <cmath>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

// Legacy leaf counters consumed by the existing injected RVV kernels.
extern "C" {
uint64_t g_prof_automorph      = 0;
uint64_t g_prof_ntt            = 0;
uint64_t g_prof_barrett        = 0;
uint64_t g_prof_decomp         = 0;
uint64_t g_prof_switch_crt     = 0;
uint64_t g_prof_barrett_scalar = 0;
uint64_t g_prof_modadd         = 0;
uint64_t g_prof_precompute_core = 0;
uint64_t g_prof_ks_core_ext    = 0;
uint64_t g_prof_ks_moddown     = 0;
}

namespace {

const char* phase_name(prof_phase_t phase) {
    switch (phase) {
    case PROF_PHASE_BABY_ROTATE: return "baby_rotate";
    case PROF_PHASE_INNER_MUL:   return "inner_evalmult";
    case PROF_PHASE_INNER_ADD:   return "inner_evaladd";
    case PROF_PHASE_GIANT_ROTATE:return "giant_rotate";
    case PROF_PHASE_GIANT_ADD:   return "giant_evaladd";
    default:                      return "none";
    }
}

const char* leaf_name(prof_leaf_t leaf) {
    switch (leaf) {
    case PROF_LEAF_AUTOMORPH:      return "automorph";
    case PROF_LEAF_NTT_FWD:        return "ntt_forward";
    case PROF_LEAF_NTT_INV:        return "ntt_inverse";
    case PROF_LEAF_BARRETT_VV:     return "barrett_vv";
    case PROF_LEAF_BARRETT_SCALAR: return "barrett_scalar";
    case PROF_LEAF_SWITCH_CRT_NORMALIZE: return "approx_switch_crt_normalize";
    case PROF_LEAF_SWITCH_CRT_MAC_REDUCE: return "approx_switch_crt_mac_reduce";
    case PROF_LEAF_EVALADD_COMPOSITE: return "evaladd_towerwise_composite";
    case PROF_LEAF_MODADD:         return "modadd";
    case PROF_LEAF_MODSUB:         return "modsub";
    default:                        return "unknown";
    }
}

const char* parent_name(prof_parent_t parent) {
    switch (parent) {
    case PROF_PARENT_PRECOMPUTE_CORE: return "keyswitch_precompute_core";
    case PROF_PARENT_FASTKS_CORE_EXT: return "fastks_core_ext";
    case PROF_PARENT_FASTKS_MAC:      return "fastks_mac_accumulate";
    case PROF_PARENT_APPROX_MODDOWN:  return "approx_moddown";
    case PROF_PARENT_MODDOWN_P_PREP:  return "moddown_p_extract_intt";
    case PROF_PARENT_MODDOWN_Q_COMBINE:return "moddown_q_combine_ntt";
    case PROF_PARENT_FASTKS_CORE:     return "fastks_core_total";
    default:                           return "unknown";
    }
}

void reset_all_counters() {
    g_prof_automorph = g_prof_ntt = g_prof_barrett = g_prof_decomp = 0;
    g_prof_switch_crt = g_prof_barrett_scalar = g_prof_modadd = 0;
    g_prof_precompute_core = g_prof_ks_core_ext = g_prof_ks_moddown = 0;
    prof_reset_ledger();
}

class PhaseScope {
  public:
    explicit PhaseScope(prof_phase_t phase)
        : previous_(g_prof_active_phase), phase_(phase), start_(rdcycle()) {
        g_prof_active_phase = phase;
    }

    ~PhaseScope() {
        const uint64_t elapsed = rdcycle() - start_;
        prof_record_phase(phase_, elapsed);
        g_prof_active_phase = previous_;
    }

  private:
    uint32_t previous_;
    prof_phase_t phase_;
    uint64_t start_;
};

void profile_evaladd(const lbcrypto::CryptoContext<lbcrypto::DCRTPoly>& cc,
                     lbcrypto::Ciphertext<lbcrypto::DCRTPoly>& lhs,
                     const lbcrypto::Ciphertext<lbcrypto::DCRTPoly>& rhs) {
    /* EvalAdd's arithmetic is inline in this OpenFHE build.  Its call-level
     * timing is therefore the authoritative category, not an absent hook. */
    const uint64_t elements = lhs->GetElements().empty()
        ? 0
        : static_cast<uint64_t>(lhs->GetElements()[0].GetNumOfElements()) * RING_DIM;
    const uint64_t t0 = rdcycle();
    cc->EvalAddInPlace(lhs, rhs);
    prof_record_leaf(PROF_LEAF_EVALADD_COMPOSITE, rdcycle() - t0, elements);
}

uint64_t phase_leaf_cycles(prof_phase_t phase) {
    uint64_t total = 0;
    for (uint32_t leaf = 0; leaf < PROF_LEAF_COUNT; ++leaf)
        total += g_prof_leaf_cycles[phase][leaf];
    return total;
}

void print_ledger(uint64_t total_cycles, int baby, int giant, int n) {
    uint64_t summed_phase_cycles = 0;
    std::printf("\n=== MATVEC_WORKLOAD_LEDGER_V1 ===\n");
    std::printf("config,RING_DIM=%d,BATCH_SIZE=%d,baby=%d,giant=%d\n",
                RING_DIM, n, baby, giant);
    std::printf("topology,7 baby rotate + 64 evalmult + 56 inner evaladd + 7 giant rotate + 7 giant evaladd\n");
    std::printf("full_matvec_cycles,%llu\n",
                static_cast<unsigned long long>(total_cycles));

    std::printf("\n[phase_totals]\n");
    std::printf("phase,calls,cycles,leaf_cycles,phase_self_or_other\n");
    for (uint32_t p = PROF_PHASE_BABY_ROTATE; p < PROF_PHASE_COUNT; ++p) {
        const auto phase = static_cast<prof_phase_t>(p);
        const uint64_t phase_total = g_prof_phase_cycles[p];
        const uint64_t leaf_total = phase_leaf_cycles(phase);
        const uint64_t other = (phase_total > leaf_total) ? phase_total - leaf_total : 0;
        summed_phase_cycles += phase_total;
        std::printf("%s,%llu,%llu,%llu,%llu\n", phase_name(phase),
                    static_cast<unsigned long long>(g_prof_phase_calls[p]),
                    static_cast<unsigned long long>(phase_total),
                    static_cast<unsigned long long>(leaf_total),
                    static_cast<unsigned long long>(other));
    }
    const uint64_t orchestration = (total_cycles > summed_phase_cycles)
        ? total_cycles - summed_phase_cycles : 0;
    std::printf("bsgs_orchestration,1,%llu,0,%llu\n",
                static_cast<unsigned long long>(orchestration),
                static_cast<unsigned long long>(orchestration));

    std::printf("\n[leaf_attribution]\n");
    std::printf("phase,leaf,calls,cycles,elements_or_coefficient_products\n");
    for (uint32_t p = PROF_PHASE_BABY_ROTATE; p < PROF_PHASE_COUNT; ++p) {
        for (uint32_t l = 0; l < PROF_LEAF_COUNT; ++l) {
            if (g_prof_leaf_calls[p][l] == 0)
                continue;
            std::printf("%s,%s,%llu,%llu,%llu\n",
                        phase_name(static_cast<prof_phase_t>(p)),
                        leaf_name(static_cast<prof_leaf_t>(l)),
                        static_cast<unsigned long long>(g_prof_leaf_calls[p][l]),
                        static_cast<unsigned long long>(g_prof_leaf_cycles[p][l]),
                        static_cast<unsigned long long>(g_prof_leaf_elements[p][l]));
        }
    }

    std::printf("\n[parent_attribution]\n");
    std::printf("phase,parent,calls,inclusive_cycles,exclusive_self_cycles\n");
    for (uint32_t p = PROF_PHASE_BABY_ROTATE; p < PROF_PHASE_COUNT; ++p) {
        for (uint32_t q = 0; q < PROF_PARENT_COUNT; ++q) {
            if (g_prof_parent_calls[p][q] == 0)
                continue;
            std::printf("%s,%s,%llu,%llu,%llu\n",
                        phase_name(static_cast<prof_phase_t>(p)),
                        parent_name(static_cast<prof_parent_t>(q)),
                        static_cast<unsigned long long>(g_prof_parent_calls[p][q]),
                        static_cast<unsigned long long>(g_prof_parent_inclusive[p][q]),
                        static_cast<unsigned long long>(g_prof_parent_exclusive[p][q]));
        }
    }

    std::printf("\n[legacy_cross_check]\n");
    std::printf("legacy_ntt=%llu,legacy_barrett_vv=%llu,legacy_barrett_scalar=%llu,"
                "legacy_switchcrt=%llu,legacy_modadd=%llu,legacy_automorph=%llu\n",
                static_cast<unsigned long long>(g_prof_ntt),
                static_cast<unsigned long long>(g_prof_barrett),
                static_cast<unsigned long long>(g_prof_barrett_scalar),
                static_cast<unsigned long long>(g_prof_switch_crt),
                static_cast<unsigned long long>(g_prof_modadd),
                static_cast<unsigned long long>(g_prof_automorph));
}

}  // namespace

int main(int argc, char** argv) {
    using namespace lbcrypto;

    const std::string dir = (argc > 1) ? argv[1] : "matvec_data_rvv";
    const int n = BATCH_SIZE;
    const int baby = static_cast<int>(std::sqrt(static_cast<double>(n)));
    const int giant = n / baby;

    std::cout << "bench_matvec_profile: RING_DIM=" << RING_DIM
              << " n=" << n << " baby=" << baby << " giant=" << giant
              << " <- " << dir << std::endl;

    CryptoContext<DCRTPoly> cc;
    if (!Serial::DeserializeFromFile(dir + "/cc.bin", cc, SerType::BINARY)) {
        std::cerr << "ERROR deserializing cc\n";
        return 1;
    }
    cc->ClearEvalMultKeys();
    cc->ClearEvalAutomorphismKeys();
    {
        std::ifstream f(dir + "/mult.bin", std::ios::binary);
        if (!cc->DeserializeEvalMultKey(f, SerType::BINARY)) {
            std::cerr << "ERROR deserializing mult key\n";
            return 1;
        }
    }
    {
        std::ifstream f(dir + "/rot.bin", std::ios::binary);
        if (!cc->DeserializeEvalAutomorphismKey(f, SerType::BINARY)) {
            std::cerr << "ERROR deserializing rotation keys\n";
            return 1;
        }
    }

    Ciphertext<DCRTPoly> ct;
    if (!Serial::DeserializeFromFile(dir + "/ct.bin", ct, SerType::BINARY)) {
        std::cerr << "ERROR deserializing ct\n";
        return 1;
    }

    std::vector<Plaintext> pt_diag(n);
    for (int d = 0; d < n; ++d) {
        std::vector<double> v(n);
        for (int i = 0; i < n; ++i)
            v[i] = ((i * 3 + d * 7 + 1) % 100) * 0.01;
        pt_diag[d] = cc->MakeCKKSPackedPlaintext(v);
    }

    // Warm-up has exactly the normal MatVec structure but no active phase and
    // is excluded from every ledger counter.
    auto warmup_bsgs = [&]() {
        std::vector<Ciphertext<DCRTPoly>> ct_b(baby);
        ct_b[0] = ct;
        for (int j = 1; j < baby; ++j)
            ct_b[j] = cc->EvalRotate(ct, j);
        Ciphertext<DCRTPoly> result;
        for (int g = 0; g < giant; ++g) {
            Ciphertext<DCRTPoly> inner = cc->EvalMult(ct_b[0], pt_diag[g * baby]);
            for (int j = 1; j < baby; ++j)
                cc->EvalAddInPlace(inner, cc->EvalMult(ct_b[j], pt_diag[g * baby + j]));
            if (g == 0)
                result = inner;
            else
                cc->EvalAddInPlace(result, cc->EvalRotate(inner, g * baby));
        }
        return result;
    };
    auto warmup = warmup_bsgs();
    (void)warmup;

    reset_all_counters();
    const uint64_t full_start = rdcycle();

    std::vector<Ciphertext<DCRTPoly>> ct_b(baby);
    ct_b[0] = ct;
    for (int j = 1; j < baby; ++j) {
        PhaseScope scope(PROF_PHASE_BABY_ROTATE);
        ct_b[j] = cc->EvalRotate(ct, j);
    }

    Ciphertext<DCRTPoly> result;
    for (int g = 0; g < giant; ++g) {
        Ciphertext<DCRTPoly> inner;
        {
            PhaseScope scope(PROF_PHASE_INNER_MUL);
            inner = cc->EvalMult(ct_b[0], pt_diag[g * baby]);
        }
        for (int j = 1; j < baby; ++j) {
            Ciphertext<DCRTPoly> product;
            {
                PhaseScope scope(PROF_PHASE_INNER_MUL);
                product = cc->EvalMult(ct_b[j], pt_diag[g * baby + j]);
            }
            {
                PhaseScope scope(PROF_PHASE_INNER_ADD);
                profile_evaladd(cc, inner, product);
            }
        }
        if (g == 0) {
            result = inner;
        } else {
            Ciphertext<DCRTPoly> rotated;
            {
                PhaseScope scope(PROF_PHASE_GIANT_ROTATE);
                rotated = cc->EvalRotate(inner, g * baby);
            }
            {
                PhaseScope scope(PROF_PHASE_GIANT_ADD);
                profile_evaladd(cc, result, rotated);
            }
        }
    }

    const uint64_t full_cycles = rdcycle() - full_start;
    (void)result;
    print_ledger(full_cycles, baby, giant, n);
    return 0;
}
