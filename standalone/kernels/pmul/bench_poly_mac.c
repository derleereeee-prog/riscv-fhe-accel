/*
 * bench_poly_mac.c — BSGS Baby Step MAC benchmark
 *
 * Models K iterations of:
 *   acc[i] = (acc[i] + diag[j][i] * ct[i]) mod q
 *
 * Compares scalar vs RVV (poly_mac_rvv.o).
 * K=64 matches sqrt(4096) baby-step count for N=4096 slots.
 */

#include "poly_mac_rvv.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef GEM5_QUICK
#define BENCH_REPS 1
#else
#define BENCH_REPS 5
#endif
#define MAX_K      64

/* ── helpers ──────────────────────────────────────────────────────────────── */

static uint64_t rdcycle(void) {
    uint64_t v;
    __asm__ volatile("rdcycle %0" : "=r"(v));
    return v;
}

static int msb64(uint64_t x) {
    return x == 0 ? 0 : 64 - __builtin_clzll(x);
}

static uint64_t compute_mu(uint64_t q) {
    int shift = 2 * msb64(q) + 3;
    if (shift >= 128) return 0;
    __uint128_t num = (__uint128_t)1 << shift;
    return (uint64_t)(num / q);
}

/* Scalar fused MAC — noinline + optnone prevents auto-vectorization */
__attribute__((noinline, optnone))
static void scalar_poly_mac(
        uint64_t *acc, const uint64_t *a, const uint64_t *b, size_t n,
        uint64_t q, uint64_t mu, int n_shift, int n7)
{
    for (size_t i = 0; i < n; i++) {
        __uint128_t prod = (__uint128_t)a[i] * b[i];
        uint64_t lo = (uint64_t)prod, hi = (uint64_t)(prod >> 64);
        uint64_t x1 = (lo >> n_shift) | (hi << (64 - n_shift));
        __uint128_t p2 = (__uint128_t)x1 * mu;
        uint64_t p2lo = (uint64_t)p2, p2hi = (uint64_t)(p2 >> 64);
        uint64_t q_est = (p2lo >> n7) | (p2hi << (64 - n7));
        uint64_t res = lo - (uint64_t)((__uint128_t)q_est * q);
        if (res >= q) res -= q;
        if (res >= q) res -= q;
        uint64_t sum = acc[i] + res;
        if (sum >= q) sum -= q;
        acc[i] = sum;
    }
}

/* LFSR */
static uint64_t g_rand;
static uint64_t next_rand(void) {
    g_rand ^= g_rand << 13;
    g_rand ^= g_rand >> 7;
    g_rand ^= g_rand << 17;
    return g_rand;
}

/* ── per-case benchmark ───────────────────────────────────────────────────── */

static void run_bench(uint32_t N, int K, uint64_t q, const char *label)
{
    int msb     = msb64(q);
    int n_shift = msb - 2;
    int n7      = n_shift + 7;
    int n64     = 64 - n_shift;
    int n764    = 64 - n7;

    if (n7 >= 64) {
        printf("  SKIP %s N=%-5u K=%d (n7=%d >= 64)\n", label, N, K, n7);
        return;
    }

    uint64_t mu = compute_mu(q);

    /* K diagonal polynomials + one ciphertext poly + two accumulators */
    uint64_t **diags = malloc(K * sizeof(uint64_t *));
    uint64_t *diag_data = malloc((size_t)K * N * sizeof(uint64_t));
    for (int j = 0; j < K; j++)
        diags[j] = diag_data + (size_t)j * N;
    uint64_t *ct          = malloc(N * sizeof(uint64_t));
    uint64_t *acc_scalar  = malloc(N * sizeof(uint64_t));
    uint64_t *acc_rvv     = malloc(N * sizeof(uint64_t));
    uint64_t *acc_held    = malloc(N * sizeof(uint64_t));

    /* fill with reproducible data */
    g_rand = 0xcafe12345678ULL ^ (uint64_t)N ^ (uint64_t)K ^ q;
    for (int j = 0; j < K; j++)
        for (uint32_t i = 0; i < N; i++)
            diags[j][i] = next_rand() % q;
    for (uint32_t i = 0; i < N; i++)
        ct[i] = next_rand() % q;

    /* warm-up */
    memset(acc_scalar, 0, N * sizeof(uint64_t));
    memset(acc_rvv,    0, N * sizeof(uint64_t));
    memset(acc_held,   0, N * sizeof(uint64_t));
    for (int j = 0; j < K; j++) {
        scalar_poly_mac(acc_scalar, diags[j], ct, N, q, mu, n_shift, n7);
        poly_mac_rvv(acc_rvv, diags[j], ct, N, q, mu, n_shift, n7, n64, n764);
    }
    poly_mac_diags_held_rvv(acc_held, diag_data, ct, N, K, q, mu,
                            n_shift, n7, n64, n764);

    /* scalar: best-of-BENCH_REPS, K full baby steps each rep */
    uint64_t best_scalar = UINT64_MAX;
    for (int r = 0; r < BENCH_REPS; r++) {
        memset(acc_scalar, 0, N * sizeof(uint64_t));
        uint64_t t0 = rdcycle();
        for (int j = 0; j < K; j++)
            scalar_poly_mac(acc_scalar, diags[j], ct, N, q, mu, n_shift, n7);
        uint64_t t1 = rdcycle();
        if (t1 - t0 < best_scalar) best_scalar = t1 - t0;
    }

    /* RVV: best-of-BENCH_REPS */
    uint64_t best_rvv = UINT64_MAX;
    for (int r = 0; r < BENCH_REPS; r++) {
        memset(acc_rvv, 0, N * sizeof(uint64_t));
        uint64_t t0 = rdcycle();
        for (int j = 0; j < K; j++)
            poly_mac_rvv(acc_rvv, diags[j], ct, N, q, mu, n_shift, n7, n64, n764);
        uint64_t t1 = rdcycle();
        if (t1 - t0 < best_rvv) best_rvv = t1 - t0;
    }

    /* held-acc RVV: one accumulator load/store across all K diagonals */
    uint64_t best_held = UINT64_MAX;
    for (int r = 0; r < BENCH_REPS; r++) {
        memset(acc_held, 0, N * sizeof(uint64_t));
        uint64_t t0 = rdcycle();
        poly_mac_diags_held_rvv(acc_held, diag_data, ct, N, K, q, mu,
                                n_shift, n7, n64, n764);
        uint64_t t1 = rdcycle();
        if (t1 - t0 < best_held) best_held = t1 - t0;
    }

    /* correctness: scalar result must equal RVV result */
    int mismatch = 0;
    int held_mismatch = 0;
    for (uint32_t i = 0; i < N; i++)
        if (acc_scalar[i] != acc_rvv[i]) mismatch++;
    for (uint32_t i = 0; i < N; i++)
        if (acc_scalar[i] != acc_held[i]) held_mismatch++;

    uint64_t sp_x10 = (best_rvv > 0) ? (best_scalar * 10) / best_rvv : 0;
    uint64_t held_x10 = (best_held > 0) ? (best_scalar * 10) / best_held : 0;
    double elem_ops = (double)N * K;

    printf("  N=%-6u K=%-3d %s [rvv:%s held:%s]"
           "  scalar=%8llu(%4.1fcyc/e)  rvv=%8llu(%4.1fcyc/e)  held=%8llu(%4.1fcyc/e)"
           "  speedup rvv=%lu.%lux held=%lu.%lux\n",
           N, K, label,
           mismatch == 0 ? "OK" : "!!",
           held_mismatch == 0 ? "OK" : "!!",
           (unsigned long long)best_scalar, (double)best_scalar / elem_ops,
           (unsigned long long)best_rvv,    (double)best_rvv    / elem_ops,
           (unsigned long long)best_held,   (double)best_held   / elem_ops,
           (unsigned long)(sp_x10 / 10), (unsigned long)(sp_x10 % 10),
           (unsigned long)(held_x10 / 10), (unsigned long)(held_x10 % 10));

    free(diags);
    free(diag_data);
    free(ct); free(acc_scalar); free(acc_rvv);
    free(acc_held);
}

/* ── main ─────────────────────────────────────────────────────────────────── */

int main(void)
{
    printf("bench_poly_mac: VLEN=512  BENCH_REPS=%d (best-of)\n", BENCH_REPS);
    printf("  models BSGS Baby Step: K iterations of acc += diag[j] * ct\n");
    printf("  cyc/e = cycles / (N * K)\n\n");

    static const struct { uint64_t q; const char *label; } primes[] = {
        { 1125899906842597ULL,  "q~50bit" },
        { 36028797018963913ULL, "q~55bit" },
    };
    static const uint32_t ns[] = { 4096, 8192 };

#ifdef GEM5_QUICK
    run_bench(4096, MAX_K, primes[0].q, primes[0].label);
    return 0;
#endif

    for (int pi = 0; pi < 2; pi++) {
        printf("=== %s (q=%llu) ===\n",
               primes[pi].label, (unsigned long long)primes[pi].q);
        for (int ni = 0; ni < 2; ni++)
            run_bench(ns[ni], MAX_K, primes[pi].q, primes[pi].label);
        printf("\n");
    }

    return 0;
}
