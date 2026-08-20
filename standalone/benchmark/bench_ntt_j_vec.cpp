/*
 * Compare NTT implementations on N=1024:
 *   A) Korn-Lambiote (via OpenFHE SetFormat): strided stores, baseline
 *   B) J-vec DIT/GS DIF (ntt_j_vec_forward/inverse_rvv): unit-stride
 *
 * Both use the same twiddle tables captured from the first NTT call.
 * Correctness: j-vec output must match OpenFHE reference.
 */
#include "binfhecontext.h"
#include "ntt-rvv.h"
#include <cstdio>
#include <cstring>
#include <vector>

static inline uint64_t rdcycle() {
    uint64_t v; __asm__ volatile("rdcycle %0" : "=r"(v)); return v;
}

static const int NPOLYS = 32;   /* ring buffer to avoid cache aliasing */
static const int REPS   = 3018; /* 503 iters × 6 NTTs — full STD128 EvalBinGate NTT load */

int main() {
    using namespace lbcrypto;

    printf("bench_ntt_j_vec: STD128, N=1024\n");

    BinFHEContext cc;
    cc.GenerateBinFHEContext(STD128, GINX);
    auto polyParams = cc.GetParams()->GetRingGSWParams()->GetPolyParams();
    uint32_t N  = cc.GetParams()->GetRingGSWParams()->GetN();
    uint64_t Qv = cc.GetParams()->GetRingGSWParams()->GetQ().ConvertToInt<uint64_t>();
    printf("Ring: N=%u, Q=%llu\n", N, (unsigned long long)Qv);

    /* Trigger one NTT to capture twiddle tables */
    NativePoly seed(polyParams, Format::COEFFICIENT, true);
    for (uint32_t k = 0; k < N; k++) seed[k] = NativeInteger((k + 1) % Qv);
    seed.SetFormat(Format::EVALUATION);
    seed.SetFormat(Format::COEFFICIENT);

    if (!g_ntt_root_table || !g_intt_root_table) {
        printf("ERROR: twiddle tables not captured\n");
        return 1;
    }
    printf("Twiddle tables captured (g_ntt_N=%u)\n", g_ntt_N);

    /* Compute N^{-1} mod Q for j-vec INTT */
    uint64_t N_inv = 1, base = N % Qv, exp = Qv - 2;
    for (; exp; exp >>= 1) {
        if (exp & 1) N_inv = (__uint128_t)N_inv * base % Qv;
        base = (__uint128_t)base * base % Qv;
    }
    uint64_t N_inv_precon = ((__uint128_t)N_inv << 64) / Qv;

    /* ---- Benchmark A: Korn-Lambiote via NativePoly::SetFormat ---- */
    std::vector<NativePoly> polys(NPOLYS, NativePoly(polyParams, Format::COEFFICIENT, true));
    for (int p = 0; p < NPOLYS; p++)
        for (uint32_t k = 0; k < N; k++)
            polys[p][k] = NativeInteger((k + p + 1) % Qv);

    /* Warmup */
    for (int p = 0; p < NPOLYS; p++) {
        polys[p].SetFormat(Format::EVALUATION);
        polys[p].SetFormat(Format::COEFFICIENT);
    }

    uint64_t t0 = rdcycle();
    for (int r = 0; r < REPS; r++) {
        NativePoly &poly = polys[r % NPOLYS];
        poly.SetFormat(Format::EVALUATION);
        poly.SetFormat(Format::COEFFICIENT);
    }
    uint64_t t_kl = rdcycle() - t0;
    uint64_t per_kl = t_kl / (2 * REPS);   /* fwd + inv each = 2 NTTs per rep */

    printf("Korn-Lambiote  (%d reps fwd+inv): total=%llu  per-NTT=%llu cyc\n",
           REPS, (unsigned long long)t_kl, (unsigned long long)per_kl);

    /* ---- Benchmark B: j-vec DIT/GS DIF ---- */
    /* Build raw buffers matching the poly values */
    std::vector<std::vector<uint64_t>> bufs(NPOLYS, std::vector<uint64_t>(N));
    for (int p = 0; p < NPOLYS; p++) {
        /* polys[p] is in COEFFICIENT format after warmup */
        for (uint32_t k = 0; k < N; k++)
            bufs[p][k] = polys[p][k].ConvertToInt<uint64_t>();
    }

    /* Warmup */
    for (int p = 0; p < NPOLYS; p++) {
        ntt_j_vec_forward_rvv(bufs[p].data(), N, Qv,
                               g_ntt_root_table, g_ntt_precon_table);
        ntt_j_vec_inverse_rvv(bufs[p].data(), N, Qv,
                               g_intt_root_table, g_intt_precon_table,
                               N_inv, N_inv_precon);
    }

    t0 = rdcycle();
    for (int r = 0; r < REPS; r++) {
        uint64_t *buf = bufs[r % NPOLYS].data();
        ntt_j_vec_forward_rvv(buf, N, Qv, g_ntt_root_table, g_ntt_precon_table);
        ntt_j_vec_inverse_rvv(buf, N, Qv, g_intt_root_table, g_intt_precon_table,
                               N_inv, N_inv_precon);
    }
    uint64_t t_jv = rdcycle() - t0;
    uint64_t per_jv = t_jv / (2 * REPS);

    printf("J-vec DIT/DIF  (%d reps fwd+inv): total=%llu  per-NTT=%llu cyc\n",
           REPS, (unsigned long long)t_jv, (unsigned long long)per_jv);

    printf("Speedup: %.2fx  (j-vec vs Korn-Lambiote)\n",
           (double)t_kl / t_jv);

    /* ---- Correctness: forward j-vec must match OpenFHE reference ---- */
    /* Fresh poly in coefficient format */
    NativePoly ref_poly(polyParams, Format::COEFFICIENT, true);
    for (uint32_t k = 0; k < N; k++)
        ref_poly[k] = NativeInteger((k + 777) % Qv);

    /* OpenFHE reference: SetFormat to EVALUATION */
    NativePoly ref_ntt = ref_poly;
    ref_ntt.SetFormat(Format::EVALUATION);

    /* j-vec forward on same data */
    std::vector<uint64_t> jv_buf(N);
    for (uint32_t k = 0; k < N; k++)
        jv_buf[k] = ref_poly[k].ConvertToInt<uint64_t>();
    ntt_j_vec_forward_rvv(jv_buf.data(), N, Qv,
                           g_ntt_root_table, g_ntt_precon_table);

    int mismatch = 0;
    for (uint32_t k = 0; k < N && !mismatch; k++) {
        uint64_t ref_val = ref_ntt[k].ConvertToInt<uint64_t>();
        if (jv_buf[k] != ref_val) {
            printf("Fwd mismatch coef=%u: jvec=%llu ref=%llu\n",
                   k, (unsigned long long)jv_buf[k], (unsigned long long)ref_val);
            mismatch = 1;
        }
    }
    printf("Forward correctness: %s\n", mismatch ? "FAIL" : "OK");

    /* Correctness: round-trip fwd→inv must recover original */
    std::vector<uint64_t> rt_buf(N);
    for (uint32_t k = 0; k < N; k++)
        rt_buf[k] = ref_poly[k].ConvertToInt<uint64_t>();
    ntt_j_vec_forward_rvv(rt_buf.data(), N, Qv, g_ntt_root_table, g_ntt_precon_table);
    ntt_j_vec_inverse_rvv(rt_buf.data(), N, Qv, g_intt_root_table, g_intt_precon_table,
                           N_inv, N_inv_precon);

    int rt_fail = 0;
    for (uint32_t k = 0; k < N && !rt_fail; k++) {
        uint64_t orig = ref_poly[k].ConvertToInt<uint64_t>();
        if (rt_buf[k] != orig) {
            printf("Roundtrip mismatch coef=%u: got=%llu orig=%llu\n",
                   k, (unsigned long long)rt_buf[k], (unsigned long long)orig);
            rt_fail = 1;
        }
    }
    printf("Roundtrip correctness: %s\n", rt_fail ? "FAIL" : "OK");

    printf("BENCH done\n");
    return 0;
}
