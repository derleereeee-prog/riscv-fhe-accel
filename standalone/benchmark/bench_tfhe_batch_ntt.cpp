/*
 * Compares sequential NTT(1024)×8 vs batch NTT(1024,B=8).
 *
 * Baseline:  8 × ntt_korn_lambiote_vector  (strided stores, single poly)
 * Batch:     batch_ntt8_forward_rvv        (unit-stride stores, 8 polys interleaved)
 *
 * The batch NTT processes the same total work (8×N butterflies) but avoids
 * the strided-store penalty that kills performance for small N.
 *
 * Equivalent TFHE workload: STD128 EvalBinGate has 503 iters × 6 NTT(1024).
 * With batch B=8: ceil(6/8)=1 batch call covers 8 NTTs per iter, but here
 * we benchmark the raw NTT throughput independently.
 */
#include "binfhecontext.h"
#include "ntt-rvv.h"
#include <cstdio>
#include <cstring>
#include <vector>

static inline uint64_t rdcycle() {
    uint64_t v; __asm__ volatile("rdcycle %0" : "=r"(v)); return v;
}

static const int B    = 8;    /* batch size = vl */
static const int REPS = 3018; /* 503 iters × 6 NTTs = same as STD128 EvalBinGate NTT load */

int main() {
    using namespace lbcrypto;

    printf("bench_tfhe_batch_ntt: STD128, N=1024, batch B=%d\n", B);

    BinFHEContext cc;
    cc.GenerateBinFHEContext(STD128, GINX);
    auto polyParams = cc.GetParams()->GetRingGSWParams()->GetPolyParams();
    uint32_t N = cc.GetParams()->GetRingGSWParams()->GetN();
    NativeInteger Q = cc.GetParams()->GetRingGSWParams()->GetQ();
    printf("Ring: N=%u, Q=%llu\n", N, (unsigned long long)Q.ConvertToInt());

    /* ------------------------------------------------------------------
     * Trigger one NTT to precompute twiddle tables and capture pointers.
     * ------------------------------------------------------------------ */
    NativePoly seed(polyParams, Format::COEFFICIENT, true);
    for (uint32_t k = 0; k < N; k++) seed[k] = NativeInteger((k + 1) % Q.ConvertToInt<uint64_t>());
    seed.SetFormat(Format::EVALUATION);   /* NTT → captures g_ntt_root_table */
    seed.SetFormat(Format::COEFFICIENT);  /* INTT → captures g_intt_root_table */

    if (!g_ntt_root_table || !g_intt_root_table) {
        printf("ERROR: twiddle tables not captured\n");
        return 1;
    }
    printf("Twiddle tables captured (g_ntt_N=%u)\n", g_ntt_N);

    /* ------------------------------------------------------------------
     * Build test data: B=8 polynomials in coefficient format.
     * ------------------------------------------------------------------ */
    std::vector<NativePoly> polys(B, NativePoly(polyParams, Format::COEFFICIENT, true));
    for (int b = 0; b < B; b++)
        for (uint32_t k = 0; k < N; k++)
            polys[b][k] = NativeInteger((k + b + 1) % Q.ConvertToInt<uint64_t>());

    /* Interleaved buffer for batch NTT */
    std::vector<uint64_t> batch_buf(B * N);

    auto pack_interleaved = [&]() {
        for (uint32_t j = 0; j < N; j++)
            for (int b = 0; b < B; b++)
                batch_buf[j * B + b] = polys[b][j].ConvertToInt<uint64_t>();
    };
    auto unpack_interleaved = [&]() {
        for (uint32_t j = 0; j < N; j++)
            for (int b = 0; b < B; b++)
                polys[b][j] = NativeInteger(batch_buf[j * B + b]);
    };

    /* ------------------------------------------------------------------
     * Benchmark A: sequential NTT — 8 × SetFormat(EVALUATION)
     * Each SetFormat calls ntt_korn_lambiote_vector (strided stores).
     * ------------------------------------------------------------------ */
    /* Warmup */
    for (int b = 0; b < B; b++) polys[b].SetFormat(Format::EVALUATION);
    for (int b = 0; b < B; b++) polys[b].SetFormat(Format::COEFFICIENT);

    uint64_t t0 = rdcycle();
    for (int r = 0; r < REPS / B; r++) {
        for (int b = 0; b < B; b++) polys[b].SetFormat(Format::EVALUATION);
        for (int b = 0; b < B; b++) polys[b].SetFormat(Format::COEFFICIENT);
    }
    uint64_t t_seq = rdcycle() - t0;
    /* Each rep does B fwd + B inv NTTs; total = REPS/B * 2B = 2*REPS NTTs */
    uint64_t per_ntt_seq = t_seq / (2 * REPS);

    printf("Sequential NTT (Korn-Lambiote, %d reps of 2×8): total=%llu  per-NTT=%llu cyc\n",
           REPS / B,
           (unsigned long long)t_seq,
           (unsigned long long)per_ntt_seq);

    /* ------------------------------------------------------------------
     * Benchmark B: batch NTT — batch_ntt8_forward/inverse_rvv
     * Unit-stride loads/stores, 8 polys interleaved.
     * ------------------------------------------------------------------ */

    /* Need cycloOrderInv for INTT scaling factor */
    /* OpenFHE computes it as N^{-1} mod Q. We derive from the captured
     * preconCycloOrderInv stored in the INTT tables, but the simplest
     * approach: compute mod inverse via Fermat's little theorem. */
    uint64_t Qval = Q.ConvertToInt<uint64_t>();
    /* Compute N_inv = N^{Q-2} mod Q via fast exponentiation */
    uint64_t N_inv = 1, base = N % Qval, exp = Qval - 2;
    for (; exp; exp >>= 1) {
        if (exp & 1) N_inv = (__uint128_t)N_inv * base % Qval;
        base = (__uint128_t)base * base % Qval;
    }
    /* Shoup precomputation: floor(N_inv * 2^64 / Q) */
    uint64_t N_inv_precon = ((__uint128_t)N_inv << 64) / Qval;

    /* Warmup */
    pack_interleaved();
    batch_ntt8_forward_rvv(batch_buf.data(), N, Qval, g_ntt_root_table, g_ntt_precon_table);
    batch_ntt8_inverse_rvv(batch_buf.data(), N, Qval, g_intt_root_table, g_intt_precon_table,
                           N_inv, N_inv_precon);

    pack_interleaved();
    t0 = rdcycle();
    for (int r = 0; r < REPS / B; r++) {
        batch_ntt8_forward_rvv(batch_buf.data(), N, Qval,
                               g_ntt_root_table, g_ntt_precon_table);
        batch_ntt8_inverse_rvv(batch_buf.data(), N, Qval,
                               g_intt_root_table, g_intt_precon_table,
                               N_inv, N_inv_precon);
    }
    uint64_t t_batch = rdcycle() - t0;
    uint64_t per_ntt_batch = t_batch / (2 * REPS);

    printf("Batch    NTT (interleaved, %d reps of 2×8): total=%llu  per-NTT=%llu cyc\n",
           REPS / B,
           (unsigned long long)t_batch,
           (unsigned long long)per_ntt_batch);

    printf("Speedup: %.2fx  (batch vs sequential)\n",
           (double)t_seq / t_batch);

    /* ------------------------------------------------------------------
     * Quick correctness check: one forward batch should match sequential.
     * ------------------------------------------------------------------ */
    pack_interleaved();
    batch_ntt8_forward_rvv(batch_buf.data(), N, Qval, g_ntt_root_table, g_ntt_precon_table);
    unpack_interleaved();

    /* Run sequential NTT on fresh copies */
    std::vector<NativePoly> ref(B, NativePoly(polyParams, Format::COEFFICIENT, true));
    for (int b = 0; b < B; b++) {
        for (uint32_t k = 0; k < N; k++) ref[b][k] = NativeInteger((k + b + 1) % Qval);
        ref[b].SetFormat(Format::EVALUATION);
    }

    int mismatch = 0;
    for (int b = 0; b < B && !mismatch; b++)
        for (uint32_t k = 0; k < N && !mismatch; k++)
            if (polys[b][k].ConvertToInt<uint64_t>() != ref[b][k].ConvertToInt<uint64_t>()) {
                printf("Mismatch poly=%d coef=%u: batch=%llu ref=%llu\n",
                       b, k,
                       (unsigned long long)polys[b][k].ConvertToInt<uint64_t>(),
                       (unsigned long long)ref[b][k].ConvertToInt<uint64_t>());
                mismatch = 1;
            }
    printf("Correctness: %s\n", mismatch ? "FAIL" : "OK");

    printf("BENCH done\n");
    return 0;
}
