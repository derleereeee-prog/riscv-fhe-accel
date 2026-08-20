/*
 * bench_ntt_ref.cpp — standalone NTT speedup control benchmark
 *
 * Mirrors the methodology of Rodrigues et al. (TCHES 2025) test.cpp:
 *   compares a HANDWRITTEN SCALAR NTT/INTT (the control group) against our
 *   vectorized Korn-Lambiotte / Pease implementations (ntt-rvv.o), on the SAME
 *   random data and random twiddle tables.
 *
 * Why random twiddle tables: this is a TIMING benchmark, not a correctness
 * test. The instruction stream / operation count of the butterfly stages does
 * not depend on the twiddle values, so random tables give representative timing
 * while avoiding the need to compute true roots of unity. (Same choice as the
 * reference paper.)
 *
 * This is the "apples-to-apples" baseline that the reference paper reports in
 * its Table 2 (scalar handwritten NTT vs vector NTT). It COMPLEMENTS — does not
 * replace — our OpenFHE-integrated comparison (vector KL NTT vs OpenFHE's own
 * optimized native scalar NTT), which yields a more conservative ratio because
 * OpenFHE's native scalar NTT is already much faster than a naive handwritten one.
 *
 * The scalar functions here MUST stay scalar: this translation unit is compiled
 * with -fno-vectorize -fno-slp-vectorize so the compiler does not auto-vectorize
 * the control group (which would make the comparison meaningless).
 */

#include "ntt-rvv.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>

typedef unsigned __int128 uint128_t;

static inline uint64_t rdcycle() {
    uint64_t v; __asm__ volatile("rdcycle %0" : "=r"(v)); return v;
}

static uint64_t xrand() {
    /* xorshift64 — deterministic, fast, no libc dependency in the loop */
    static uint64_t s = 0x9e3779b97f4a7c15ULL;
    s ^= s << 13; s ^= s >> 7; s ^= s << 17;
    return s;
}

static uint32_t msb(uint32_t x) { uint32_t r = 0; while (x >>= 1) ++r; return r; }

/* ──────────────────────────────────────────────────────────────────────────
 * Handwritten scalar forward NTT (Cooley-Tukey, DIT, Shoup) — CONTROL GROUP.
 * Same structure as OpenFHE's iterative NTT and the reference paper's baseline.
 * ────────────────────────────────────────────────────────────────────────── */
static void ntt_scalar(uint32_t p, uint32_t t, uint32_t logt, uint64_t modulus,
                       uint64_t *element, const uint64_t *W, const uint64_t *Wp) {
    for (uint32_t m = 1; m < p; m <<= 1, t >>= 1, --logt) {
        for (uint32_t i = 0; i < m; ++i) {
            uint64_t omega = W[i + m];
            uint64_t preconOmega = Wp[i + m];
            for (uint32_t j1 = i << logt, j2 = j1 + t; j1 < j2; ++j1) {
                uint64_t of = element[j1 + t];
                uint64_t q  = (uint64_t)(((uint128_t)of * preconOmega) >> 64);
                uint64_t r  = (uint64_t)(of * omega) - (uint64_t)(q * modulus);
                if (r >= modulus) r -= modulus;
                uint64_t lo = element[j1];
                uint64_t a  = lo + r;  if (a >= modulus) a -= modulus;
                element[j1] = a;
                a = lo - r;            if (a >= modulus) a += modulus;
                element[j1 + t] = a;
            }
        }
    }
}

/* Handwritten scalar inverse NTT (Gentleman-Sande, DIF) — CONTROL GROUP. */
static void intt_scalar(uint32_t p, uint64_t modulus, uint64_t *element,
                        const uint64_t *Wi, const uint64_t *Wip,
                        uint64_t cycloInv, uint64_t preconCycloInv) {
    /* first stage folds in the N^{-1} scaling (matches Pease structure) */
    for (uint32_t i = 0; i < (p >> 1); ++i) {
        uint64_t lo = element[2*i], hi = element[2*i + 1];
        uint64_t a = lo + hi; if (a >= modulus) a -= modulus;
        uint64_t q = (uint64_t)(((uint128_t)a * preconCycloInv) >> 64);
        a = (uint64_t)(a * cycloInv) - (uint64_t)(q * modulus);
        if (a >= modulus) a -= modulus;
        element[i] = a;
    }
    for (uint32_t m = p >> 2, t = 2, logt = 2; m >= 1; m >>= 1, t <<= 1, ++logt) {
        for (uint32_t i = 0; i < m; ++i) {
            uint64_t omega = Wi[i + m];
            uint64_t preconOmega = Wip[i + m];
            for (uint32_t j1 = i << logt, j2 = j1 + t; j1 < j2; ++j1) {
                uint64_t hi = element[j1 + t], lo = element[j1];
                uint64_t a = lo + hi; if (a >= modulus) a -= modulus;
                element[j1] = a;
                a = lo - hi; if (a >= modulus) a += modulus;
                uint64_t q = (uint64_t)(((uint128_t)a * preconOmega) >> 64);
                a = (uint64_t)(a * omega) - (uint64_t)(q * modulus);
                if (a >= modulus) a -= modulus;
                element[j1 + t] = a;
            }
        }
    }
}

static void bench_one(uint32_t p, uint64_t modulus) {
    uint64_t *in_s  = (uint64_t*)malloc(p * sizeof(uint64_t));
    uint64_t *in_v  = (uint64_t*)malloc(p * sizeof(uint64_t));
    uint64_t *W     = (uint64_t*)malloc(p * sizeof(uint64_t));
    uint64_t *Wp    = (uint64_t*)malloc(p * sizeof(uint64_t));

    for (uint32_t i = 0; i < p; ++i) {
        uint64_t v = xrand() % modulus;
        in_s[i] = in_v[i] = v;
        W[i]  = xrand() % modulus;
        Wp[i] = xrand() % modulus;
    }
    uint64_t cycloInv = xrand() % modulus, preconCycloInv = xrand() % modulus;
    uint32_t t = p >> 1, logt = msb(t);

    /* ── forward NTT: scalar control vs vector ── */
    ntt_scalar(p, t, logt, modulus, in_s, W, Wp);              /* warmup */
    uint64_t c0 = rdcycle();
    ntt_scalar(p, t, logt, modulus, in_s, W, Wp);
    uint64_t scalar_ntt = rdcycle() - c0;

    ntt_korn_lambiote_vector(p, t, logt, modulus, in_v, W, Wp); /* warmup */
    c0 = rdcycle();
    ntt_korn_lambiote_vector(p, t, logt, modulus, in_v, W, Wp);
    uint64_t vector_ntt = rdcycle() - c0;

    /* ── inverse NTT: scalar control vs vector ── */
    intt_scalar(p, modulus, in_s, W, Wp, cycloInv, preconCycloInv);  /* warmup */
    c0 = rdcycle();
    intt_scalar(p, modulus, in_s, W, Wp, cycloInv, preconCycloInv);
    uint64_t scalar_intt = rdcycle() - c0;

    intt_pease_vector_mulh(p, modulus, in_v, W, Wp, cycloInv, preconCycloInv); /* warmup */
    c0 = rdcycle();
    intt_pease_vector_mulh(p, modulus, in_v, W, Wp, cycloInv, preconCycloInv);
    uint64_t vector_intt = rdcycle() - c0;

    printf("p=%-6u  NTT:  scalar=%-9llu vector=%-9llu  %.2fx   |   "
           "INTT: scalar=%-9llu vector=%-9llu  %.2fx\n",
           p,
           (unsigned long long)scalar_ntt, (unsigned long long)vector_ntt,
           (double)scalar_ntt / (double)vector_ntt,
           (unsigned long long)scalar_intt, (unsigned long long)vector_intt,
           (double)scalar_intt / (double)vector_intt);

    free_ntts_mem();   /* reset vector aux array for next p */
    free(in_s); free(in_v); free(W); free(Wp);
}

int main() {
    /* a 50-bit NTT-friendly prime (any prime works; timing is value-independent) */
    const uint64_t modulus = 1125899906826241ULL;
    printf("bench_ntt_ref: handwritten scalar NTT (control) vs vector KL/Pease\n");
    printf("modulus = %llu\n", (unsigned long long)modulus);
    bench_one(1024,  modulus);
    bench_one(4096,  modulus);
    bench_one(16384, modulus);
    printf("BENCH done\n");
    return 0;
}
