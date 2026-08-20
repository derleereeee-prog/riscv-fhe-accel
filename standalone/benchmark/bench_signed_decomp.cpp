/*
 * bench_signed_decomp.cpp
 *
 * Benchmarks signed digit decomposition (gadget decompose) for TFHE CGGI:
 *   Scalar: mirrors OpenFHE rgsw-acc.cpp verbatim (inner loop over N)
 *   RVV:    signed_decomp_rvv_u64 (vectorized inner loop, vl=8)
 *
 * Workload: 503 iters × 2 polys = 1006 decompose calls per gate bootstrap.
 */
#include "binfhecontext.h"
#include "signed_decomp_rvv.h"
#include <cstdio>
#include <cstring>
#include <vector>

static inline uint64_t rdcycle() {
    uint64_t v; __asm__ volatile("rdcycle %0" : "=r"(v)); return v;
}

static const int REPS = 1006;  /* 503 iter × 2 polys */

/* ------------------------------------------------------------------
 * Scalar reference — identical to rgsw-acc.cpp lines 65-90
 * ------------------------------------------------------------------ */
static void scalar_decomp(
    const uint64_t *ct0, const uint64_t *ct1,
    uint64_t **out, uint32_t N, uint64_t Q,
    uint32_t gBits, uint32_t digitsG2)
{
    const int64_t  Q_int   = (int64_t)Q;
    const uint64_t QHalf   = Q >> 1;
    const int32_t  shiftMax = (int32_t)(64 - gBits);
    const int32_t  gb       = (int32_t)gBits;

    for (uint32_t k = 0; k < N; ++k) {
        uint64_t t0 = ct0[k];
        int64_t  d0 = (t0 < QHalf) ? (int64_t)t0 : (int64_t)t0 - Q_int;
        uint64_t t1 = ct1[k];
        int64_t  d1 = (t1 < QHalf) ? (int64_t)t1 : (int64_t)t1 - Q_int;

        /* discard first digit */
        d0 = (d0 - ((d0 << shiftMax) >> shiftMax)) >> gb;
        d1 = (d1 - ((d1 << shiftMax) >> shiftMax)) >> gb;

        for (uint32_t d = 0; d < digitsG2; d += 2) {
            int64_t r0 = (d0 << shiftMax) >> shiftMax;
            d0 = (d0 - r0) >> gb;
            if (r0 < 0) r0 += Q_int;
            out[d + 0][k] += (uint64_t)r0;

            int64_t r1 = (d1 << shiftMax) >> shiftMax;
            d1 = (d1 - r1) >> gb;
            if (r1 < 0) r1 += Q_int;
            out[d + 1][k] += (uint64_t)r1;
        }
    }
}

int main() {
    using namespace lbcrypto;
    printf("bench_signed_decomp: STD128, N=1024\n");

    BinFHEContext cc;
    cc.GenerateBinFHEContext(STD128, GINX);
    const auto& gp = cc.GetParams()->GetRingGSWParams();
    uint32_t N        = gp->GetN();
    uint64_t Q        = gp->GetQ().ConvertToInt<uint64_t>();
    uint32_t gBits    = (uint32_t)__builtin_ctz(gp->GetBaseG());
    uint32_t digitsG2 = (gp->GetDigitsG() - 1) << 1;

    printf("N=%u  Q=%llu  gBits=%u  digitsG2=%u\n",
           N, (unsigned long long)Q, gBits, digitsG2);

    /* Test input data in [0, Q) */
    std::vector<uint64_t> ct0(N), ct1(N);
    for (uint32_t k = 0; k < N; k++) {
        ct0[k] = (k * 123456789ULL + 1) % Q;
        ct1[k] = (k * 987654321ULL + 2) % Q;
    }

    /* Allocate output arrays: digitsG2 buffers of N uint64_t each */
    std::vector<std::vector<uint64_t>> out_sc(digitsG2, std::vector<uint64_t>(N, 0));
    std::vector<std::vector<uint64_t>> out_rv(digitsG2, std::vector<uint64_t>(N, 0));
    std::vector<uint64_t *> sc_ptrs(digitsG2), rv_ptrs(digitsG2);
    for (uint32_t d = 0; d < digitsG2; d++) {
        sc_ptrs[d] = out_sc[d].data();
        rv_ptrs[d] = out_rv[d].data();
    }

    std::vector<uint64_t> scratch0(N), scratch1(N);

    /* ---- Warmup ---- */
    scalar_decomp(ct0.data(), ct1.data(), sc_ptrs.data(), N, Q, gBits, digitsG2);
    signed_decomp_rvv_u64(ct0.data(), ct1.data(),
                           scratch0.data(), scratch1.data(),
                           rv_ptrs.data(), N, Q, gBits, digitsG2);
    for (uint32_t d = 0; d < digitsG2; d++) {
        std::fill(out_sc[d].begin(), out_sc[d].end(), 0);
        std::fill(out_rv[d].begin(), out_rv[d].end(), 0);
    }

    /* ---- Benchmark A: Scalar ---- */
    uint64_t t0 = rdcycle();
    for (int r = 0; r < REPS; r++)
        scalar_decomp(ct0.data(), ct1.data(), sc_ptrs.data(), N, Q, gBits, digitsG2);
    uint64_t t_sc = rdcycle() - t0;
    printf("Scalar (%d reps): total=%llu  per-call=%llu cyc\n",
           REPS, (unsigned long long)t_sc, (unsigned long long)(t_sc / REPS));

    /* Reset outputs */
    for (uint32_t d = 0; d < digitsG2; d++) {
        std::fill(out_sc[d].begin(), out_sc[d].end(), 0);
        std::fill(out_rv[d].begin(), out_rv[d].end(), 0);
    }

    /* ---- Benchmark B: RVV ---- */
    t0 = rdcycle();
    for (int r = 0; r < REPS; r++)
        signed_decomp_rvv_u64(ct0.data(), ct1.data(),
                               scratch0.data(), scratch1.data(),
                               rv_ptrs.data(), N, Q, gBits, digitsG2);
    uint64_t t_rv = rdcycle() - t0;
    printf("RVV    (%d reps): total=%llu  per-call=%llu cyc\n",
           REPS, (unsigned long long)t_rv, (unsigned long long)(t_rv / REPS));
    printf("Speedup: %.2fx\n", (double)t_sc / (double)t_rv);

    /* ---- Correctness: one fresh call each ---- */
    std::vector<std::vector<uint64_t>> ref_sc(digitsG2, std::vector<uint64_t>(N, 0));
    std::vector<std::vector<uint64_t>> ref_rv(digitsG2, std::vector<uint64_t>(N, 0));
    std::vector<uint64_t *> rsc(digitsG2), rrv(digitsG2);
    for (uint32_t d = 0; d < digitsG2; d++) { rsc[d] = ref_sc[d].data(); rrv[d] = ref_rv[d].data(); }

    scalar_decomp(ct0.data(), ct1.data(), rsc.data(), N, Q, gBits, digitsG2);
    signed_decomp_rvv_u64(ct0.data(), ct1.data(),
                           scratch0.data(), scratch1.data(),
                           rrv.data(), N, Q, gBits, digitsG2);

    int fail = 0;
    for (uint32_t d = 0; d < digitsG2 && !fail; d++)
        for (uint32_t k = 0; k < N && !fail; k++)
            if (ref_sc[d][k] != ref_rv[d][k]) {
                printf("MISMATCH d=%u k=%u: scalar=%llu rvv=%llu\n",
                       d, k,
                       (unsigned long long)ref_sc[d][k],
                       (unsigned long long)ref_rv[d][k]);
                fail = 1;
            }
    printf("Correctness: %s\n", fail ? "FAIL" : "OK");
    printf("BENCH done\n");
    return 0;
}
