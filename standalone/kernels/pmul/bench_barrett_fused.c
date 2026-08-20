/* Compare two independent component multiplies with shared-p reuse. */
#include "barrett_rvv.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define REPS 5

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
    return (uint64_t)(((__uint128_t)1 << shift) / q);
}

static uint64_t rng_state;
static uint64_t next_rand(void) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

static int check_pair(const uint64_t* c0, const uint64_t* c1,
                      const uint64_t* p, const uint64_t* d0,
                      const uint64_t* d1, size_t n, uint64_t q) {
    for (size_t i = 0; i < n; ++i) {
        uint64_t e0 = (uint64_t)(((__uint128_t)c0[i] * p[i]) % q);
        uint64_t e1 = (uint64_t)(((__uint128_t)c1[i] * p[i]) % q);
        if (d0[i] != e0 || d1[i] != e1) {
            fprintf(stderr, "FAIL i=%zu got=(%llu,%llu) want=(%llu,%llu)\n",
                    i, (unsigned long long)d0[i], (unsigned long long)d1[i],
                    (unsigned long long)e0, (unsigned long long)e1);
            return 0;
        }
    }
    return 1;
}

static uint64_t checksum(const uint64_t* a, const uint64_t* b, size_t n) {
    uint64_t s = 0;
    for (size_t i = 0; i < n; ++i)
        s ^= a[i] + 0x9e3779b97f4a7c15ULL * b[i];
    return s;
}

static void run_case(size_t n, uint64_t q) {
    int n_shift = msb64(q) - 2;
    int n7 = n_shift + 7;
    int n64 = 64 - n_shift;
    int n764 = 64 - n7;
    uint64_t mu = compute_mu(q);
    uint64_t *c0 = malloc(n * sizeof(*c0));
    uint64_t *c1 = malloc(n * sizeof(*c1));
    uint64_t *p  = malloc(n * sizeof(*p));
    uint64_t *b0 = malloc(n * sizeof(*b0));
    uint64_t *b1 = malloc(n * sizeof(*b1));
    uint64_t *f0 = malloc(n * sizeof(*f0));
    uint64_t *f1 = malloc(n * sizeof(*f1));
    if (!c0 || !c1 || !p || !b0 || !b1 || !f0 || !f1) abort();

    rng_state = 0x123456789abcdef0ULL ^ n ^ q;
    for (size_t i = 0; i < n; ++i) {
        c0[i] = next_rand() % q;
        c1[i] = next_rand() % q;
        p[i]  = next_rand() % q;
    }

    barrett_mul_rvv_u64m1(c0, p, b0, n, q, mu, n_shift, n7, n64, n764);
    barrett_mul_rvv_u64m1(c1, p, b1, n, q, mu, n_shift, n7, n64, n764);
    barrett_mul_2comp_rvv_u64m1(c0, c1, p, f0, f1, n,
                                 q, mu, n_shift, n7, n64, n764);
    if (!check_pair(c0, c1, p, f0, f1, n, q)) exit(2);

    uint64_t base_best = UINT64_MAX, fused_best = UINT64_MAX;
    for (int r = 0; r < REPS; ++r) {
        uint64_t t0 = rdcycle();
        barrett_mul_rvv_u64m1(c0, p, b0, n, q, mu, n_shift, n7, n64, n764);
        barrett_mul_rvv_u64m1(c1, p, b1, n, q, mu, n_shift, n7, n64, n764);
        uint64_t t1 = rdcycle();
        if (t1 - t0 < base_best) base_best = t1 - t0;
        t0 = rdcycle();
        barrett_mul_2comp_rvv_u64m1(c0, c1, p, f0, f1, n,
                                     q, mu, n_shift, n7, n64, n764);
        t1 = rdcycle();
        if (t1 - t0 < fused_best) fused_best = t1 - t0;
    }
    printf("N=%zu base=%llu fused=%llu speedup=%llu.%02llux checksum=%016llx\n",
           n, (unsigned long long)base_best, (unsigned long long)fused_best,
           (unsigned long long)((base_best * 100) / fused_best / 100),
           (unsigned long long)((base_best * 100) / fused_best % 100),
           (unsigned long long)checksum(f0, f1, n));
    free(c0); free(c1); free(p); free(b0); free(b1); free(f0); free(f1);
}

int main(void) {
    puts("bench_barrett_fused: baseline=2 vector calls, fused=shared p tile");
    run_case(256, 1125899906842597ULL);
    run_case(4096, 1125899906842597ULL);
    run_case(16384, 1125899906842597ULL);
    return 0;
}
