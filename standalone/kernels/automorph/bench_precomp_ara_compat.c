#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "automorph.h"

static uint64_t rdcycle_local(void) {
    uint64_t v;
    __asm__ volatile("rdcycle %0" : "=r"(v));
    return v;
}

static uint64_t g_rand;
static uint64_t next_rand(void) {
    g_rand ^= g_rand << 13;
    g_rand ^= g_rand >> 7;
    g_rand ^= g_rand << 17;
    return g_rand;
}

static uint32_t modinv_u32(uint32_t a, uint32_t m) {
    int64_t t = 0, new_t = 1;
    int64_t r = m, new_r = a;
    while (new_r != 0) {
        int64_t q = r / new_r;
        int64_t tmp_t = t - q * new_t;
        t = new_t;
        new_t = tmp_t;
        int64_t tmp_r = r - q * new_r;
        r = new_r;
        new_r = tmp_r;
    }
    if (t < 0) t += m;
    return (uint32_t)t;
}

int main(void) {
    const uint32_t N = 4096;
    const uint32_t k = 257;
    const uint32_t kinv = modinv_u32(k, N);

    uint64_t *src   = malloc(N * sizeof(uint64_t));
    uint64_t *dst_s = malloc(N * sizeof(uint64_t));
    uint64_t *dst_v = malloc(N * sizeof(uint64_t));
    uint32_t *precomp = malloc(N * sizeof(uint32_t));

    g_rand = 0x123456789abcdef0ULL ^ N ^ k;
    for (uint32_t i = 0; i < N; i++) {
        src[i] = next_rand();
        precomp[i] = (uint32_t)(((uint64_t)i * kinv) % N);
    }
    memset(dst_s, 0, N * sizeof(uint64_t));
    memset(dst_v, 0, N * sizeof(uint64_t));

    printf("bench_precomp_ara_compat: N=%u k=%u\n", N, k);

    uint64_t t0 = rdcycle_local();
    for (uint32_t j = 0; j < N; ++j)
        dst_s[j] = src[precomp[j]];
    uint64_t scalar_cycles = rdcycle_local() - t0;

    t0 = rdcycle_local();
    automorph_precomp_rvv(src, dst_v, precomp, N);
    uint64_t rvv_cycles = rdcycle_local() - t0;

    for (uint32_t i = 0; i < N; ++i) {
        if (dst_s[i] != dst_v[i]) {
            printf("Mismatch at %u: s=%llu v=%llu\n",
                   i,
                   (unsigned long long)dst_s[i],
                   (unsigned long long)dst_v[i]);
            return 1;
        }
    }

    printf("[scalar-cycles]: %llu\n", (unsigned long long)scalar_cycles);
    printf("[rvv-cycles]: %llu\n", (unsigned long long)rvv_cycles);

    free(src);
    free(dst_s);
    free(dst_v);
    free(precomp);
    return 0;
}
