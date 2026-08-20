/*
 * bench_barrett.c — standalone Barrett modmul benchmark
 *
 * Compares scalar vs RVV (barrett-rvv.o) for representative prime sizes.
 * Timing: rdcycle CSR, best-of-BENCH_REPS to suppress gem5 startup noise.
 *
 * Build: see Makefile target bench_barrett (links with barrett-rvv.o)
 */

#include "barrett_rvv.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

#define BENCH_REPS 5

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

/* Scalar Barrett — noinline + optnone prevents clang auto-vectorization */
__attribute__((noinline, optnone))
static void scalar_barrett_batch(
        const uint64_t *a, const uint64_t *b, uint64_t *out, size_t n,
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
        out[i] = res;
    }
}

/* Simple LFSR for reproducible input data */
static uint64_t g_rand;
static uint64_t next_rand(void) {
    g_rand ^= g_rand << 13;
    g_rand ^= g_rand >> 7;
    g_rand ^= g_rand << 17;
    return g_rand;
}

/* ── per-case benchmark ───────────────────────────────────────────────────── */

static void run_bench(uint32_t N, uint64_t q, const char *label)
{
    int msb     = msb64(q);
    int n_shift = msb - 2;
    int n7      = n_shift + 7;
    int n64     = 64 - n_shift;
    int n764    = 64 - n7;

    if (n7 >= 64) {
        printf("  SKIP %s N=%-5u (n7=%d >= 64)\n", label, N, n7);
        return;
    }

    uint64_t mu = compute_mu(q);

    uint64_t *a   = malloc(N * sizeof(uint64_t));
    uint64_t *b   = malloc(N * sizeof(uint64_t));
    uint64_t *out = malloc(N * sizeof(uint64_t));

    g_rand = 0xdeadbeef12345678ULL ^ (uint64_t)N ^ q;
    for (uint32_t i = 0; i < N; i++) {
        a[i] = next_rand() % q;
        b[i] = next_rand() % q;
    }

    /* warm-up */
    scalar_barrett_batch(a, b, out, N, q, mu, n_shift, n7);
    barrett_mul_rvv_u64m1(a, b, out, N, q, mu, n_shift, n7, n64, n764);

    /* scalar: best-of-BENCH_REPS */
    uint64_t best_scalar = UINT64_MAX;
    for (int r = 0; r < BENCH_REPS; r++) {
        uint64_t t0 = rdcycle();
        scalar_barrett_batch(a, b, out, N, q, mu, n_shift, n7);
        uint64_t t1 = rdcycle();
        if (t1 - t0 < best_scalar) best_scalar = t1 - t0;
    }

    /* RVV: best-of-BENCH_REPS */
    uint64_t best_rvv = UINT64_MAX;
    for (int r = 0; r < BENCH_REPS; r++) {
        uint64_t t0 = rdcycle();
        barrett_mul_rvv_u64m1(a, b, out, N, q, mu, n_shift, n7, n64, n764);
        uint64_t t1 = rdcycle();
        if (t1 - t0 < best_rvv) best_rvv = t1 - t0;
    }

    /* integer 10x speedup to avoid floating point in gem5 */
    uint64_t sp_x10 = (best_rvv > 0) ? (best_scalar * 10) / best_rvv : 0;

    printf("  N=%-6u %s  scalar=%7llu(%4.1fcyc/e)  rvv=%7llu(%4.1fcyc/e)  speedup=%lu.%lux\n",
           N, label,
           (unsigned long long)best_scalar, (double)best_scalar / N,
           (unsigned long long)best_rvv,    (double)best_rvv    / N,
           (unsigned long)(sp_x10 / 10), (unsigned long)(sp_x10 % 10));

    free(a); free(b); free(out);
}

/* ── main ─────────────────────────────────────────────────────────────────── */

int main(void)
{
    printf("bench_barrett: VLEN=512  BENCH_REPS=%d (best-of)\n\n", BENCH_REPS);

    static const struct { uint64_t q; const char *label; } primes[] = {
        { 1125899906842597ULL,  "q~50bit" },  /* msb=50, n=48, n7=55 */
        { 36028797018963913ULL, "q~55bit" },  /* msb=55, n=53, n7=60 */
    };
    static const uint32_t ns[] = { 4096, 8192, 16384 };

    for (int pi = 0; pi < 2; pi++) {
        printf("=== %s (q=%llu) ===\n",
               primes[pi].label, (unsigned long long)primes[pi].q);
        for (int ni = 0; ni < 3; ni++)
            run_bench(ns[ni], primes[pi].q, primes[pi].label);
        printf("\n");
    }

    return 0;
}
