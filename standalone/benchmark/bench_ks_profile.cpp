// Profile EvalRotate: breakdown by automorph / NTT / Barrett / decomp
#include "common.h"
#include "profile_counters.h"

#include <cstdio>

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

static void reset_counters() {
    g_prof_automorph = g_prof_ntt = g_prof_barrett = g_prof_decomp = 0;
    g_prof_switch_crt = g_prof_barrett_scalar = g_prof_modadd = 0;
    g_prof_precompute_core = g_prof_ks_core_ext = g_prof_ks_moddown = 0;
}

int main() {
    printf("bench_ks_profile: RING_DIM=%d BATCH_SIZE=%d\n", RING_DIM, BATCH_SIZE);

    lbcrypto::KeyPair<lbcrypto::DCRTPoly> keys;
    auto cc = make_context(keys);
    cc->EvalMultKeyGen(keys.secretKey);
    cc->EvalRotateKeyGen(keys.secretKey, {1});
    printf("KeyGen done\n");

    std::vector<double> vec(BATCH_SIZE, 1.0);
    auto pt = cc->MakeCKKSPackedPlaintext(vec);
    auto ct = cc->Encrypt(keys.publicKey, pt);

#ifdef FASTKS_LAYOUT_PROBE_REDUCE
    ct = cc->EvalMult(ct, pt);
    printf("Level-changing EvalMult applied before EvalRotate, level=%u\n",
           static_cast<unsigned>(ct->GetLevel()));
#endif

    /* warm-up: 2 runs, not measured */
    for (int i = 0; i < 2; i++) cc->EvalRotate(ct, 1);

    const int N = 5;
    reset_counters();
    uint64_t t0 = rdcycle();
    for (int i = 0; i < N; i++) cc->EvalRotate(ct, 1);
    uint64_t total = rdcycle() - t0;

    uint64_t per             = total / N;
    uint64_t autom           = g_prof_automorph       / N;
    uint64_t ntt             = g_prof_ntt              / N;
    uint64_t barrett         = g_prof_barrett          / N;
    uint64_t switch_crt      = g_prof_switch_crt       / N;
    uint64_t barrett_scalar  = g_prof_barrett_scalar   / N;
    uint64_t modadd          = g_prof_modadd           / N;
    uint64_t precompute_core = g_prof_precompute_core  / N;
    uint64_t ks_core_ext     = g_prof_ks_core_ext      / N;
    uint64_t ks_moddown      = g_prof_ks_moddown       / N;

    /* leaf-level accounted (non-overlapping) */
    uint64_t accounted = autom + ntt + barrett + switch_crt + barrett_scalar + modadd;
    uint64_t other     = (per > accounted) ? per - accounted : 0;

    /* overhead = parent_total - sum_of_children_inside_it (approximation) */
    uint64_t precompute_overhead = (precompute_core > ntt + switch_crt)
                                   ? precompute_core - ntt - switch_crt : 0;
    uint64_t ks_ext_overhead     = (ks_core_ext > barrett + modadd)
                                   ? ks_core_ext - barrett - modadd : 0;

    auto pct = [&](uint64_t v) { return 100.0 * v / per; };

    printf("\n=== EvalRotate breakdown (avg over %d runs) ===\n", N);
    printf("  Total                      : %10llu cyc  100.0%%\n", (unsigned long long)per);
    printf("\n  -- leaf kernels (non-overlapping) --\n");
    printf("  NTT (fwd+inv)              : %10llu cyc  %5.1f%%\n", (unsigned long long)ntt,             pct(ntt));
    printf("  Barrett VV                 : %10llu cyc  %5.1f%%\n", (unsigned long long)barrett,         pct(barrett));
    printf("  Barrett scalar             : %10llu cyc  %5.1f%%\n", (unsigned long long)barrett_scalar,  pct(barrett_scalar));
    printf("  ApproxSwitchCRT            : %10llu cyc  %5.1f%%\n", (unsigned long long)switch_crt,      pct(switch_crt));
    printf("  ModAdd/ModSub              : %10llu cyc  %5.1f%%\n", (unsigned long long)modadd,          pct(modadd));
    printf("  Automorph                  : %10llu cyc  %5.1f%%\n", (unsigned long long)autom,           pct(autom));
    printf("  Leaf accounted             : %10llu cyc  %5.1f%%\n", (unsigned long long)accounted,       pct(accounted));
    printf("  Other (unaccounted)        : %10llu cyc  %5.1f%%\n", (unsigned long long)other,           pct(other));
    printf("\n  -- function-level totals (overlapping, for decomp) --\n");
    printf("  PrecomputeCore total       : %10llu cyc  %5.1f%%\n", (unsigned long long)precompute_core, pct(precompute_core));
    printf("    copy/loop overhead est.  : %10llu cyc  %5.1f%%\n", (unsigned long long)precompute_overhead, pct(precompute_overhead));
    printf("  FastKSCoreExt total        : %10llu cyc  %5.1f%%\n", (unsigned long long)ks_core_ext,     pct(ks_core_ext));
    printf("    copy/loop overhead est.  : %10llu cyc  %5.1f%%\n", (unsigned long long)ks_ext_overhead, pct(ks_ext_overhead));
    printf("  2x ApproxModDown total     : %10llu cyc  %5.1f%%\n", (unsigned long long)ks_moddown,      pct(ks_moddown));

    return 0;
}
