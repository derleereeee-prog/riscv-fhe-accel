/*
 * bench_barrett_ara_compat.c
 *
 * Barrett microbenchmark aligned to the Ara fhe_barrett flow:
 * - fixed q matching Ara's default script
 * - same simple LFSR input generator used in our standalone gem5 tests
 * - single timed region (no best-of-5)
 * - scalar and RVV measured separately with rdcycle
 */

#include "barrett_rvv.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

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

static uint64_t g_rand;
static uint64_t next_rand(void) {
    g_rand ^= g_rand << 13;
    g_rand ^= g_rand >> 7;
    g_rand ^= g_rand << 17;
    return g_rand;
}

int main(void) {
    const uint32_t N = 4096;
    const uint64_t q = 1125899906842597ULL;
    const uint64_t mu = compute_mu(q);
    const int msb = msb64(q);
    const int n_shift = msb - 2;
    const int n7 = n_shift + 7;
    const int n64 = 64 - n_shift;
    const int n764 = 64 - n7;

    uint64_t *a = malloc(N * sizeof(uint64_t));
    uint64_t *b = malloc(N * sizeof(uint64_t));
    uint64_t *out_s = malloc(N * sizeof(uint64_t));
    uint64_t *out_v = malloc(N * sizeof(uint64_t));

    g_rand = 0xdeadbeef12345678ULL ^ (uint64_t)N ^ q;
    for (uint32_t i = 0; i < N; i++) {
        a[i] = next_rand() % q;
        b[i] = next_rand() % q;
    }

    printf("bench_barrett_ara_compat: N=%u q=%llu\n",
           N, (unsigned long long)q);

    uint64_t t0 = rdcycle();
    scalar_barrett_batch(a, b, out_s, N, q, mu, n_shift, n7);
    uint64_t scalar_cycles = rdcycle() - t0;

    t0 = rdcycle();
    barrett_mul_rvv_u64m1(a, b, out_v, N, q, mu, n_shift, n7, n64, n764);
    uint64_t rvv_cycles = rdcycle() - t0;

    for (uint32_t i = 0; i < N; i++) {
        if (out_s[i] != out_v[i]) {
            printf("Mismatch at %u: s=%llu v=%llu\n",
                   i,
                   (unsigned long long)out_s[i],
                   (unsigned long long)out_v[i]);
            return 1;
        }
    }

    printf("[scalar-cycles]: %llu\n", (unsigned long long)scalar_cycles);
    printf("[rvv-cycles]: %llu\n", (unsigned long long)rvv_cycles);

    free(a);
    free(b);
    free(out_s);
    free(out_v);
    return 0;
}
