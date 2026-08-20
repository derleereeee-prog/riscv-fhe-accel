// Copyright 2026
//
// SPDX-License-Identifier: Apache-2.0

#include <stdint.h>

#include "runtime.h"
#include "util.h"

#include "kernel/moddown_step.h"

#ifdef SPIKE
#include <stdio.h>
#elif defined ARA_LINUX
#include <stdio.h>
#else
#include "printf.h"
#endif

#ifndef FHE_N
#define FHE_N 4096
#endif
#ifndef FHE_SIZEQ
#define FHE_SIZEQ 7
#endif
#define N FHE_N
#define SIZEQ FHE_SIZEQ

static uint64_t src[SIZEQ][N] __attribute__((aligned(32 * NR_LANES), section(".l2")));
static uint64_t switched[SIZEQ][N] __attribute__((aligned(32 * NR_LANES), section(".l2")));
static uint64_t out_s[SIZEQ][N] __attribute__((aligned(32 * NR_LANES), section(".l2")));
static uint64_t out_v[SIZEQ][N] __attribute__((aligned(32 * NR_LANES), section(".l2")));
static uint64_t q[SIZEQ] __attribute__((aligned(32 * NR_LANES), section(".l2")));
static uint64_t pinv[SIZEQ] __attribute__((aligned(32 * NR_LANES), section(".l2")));
static uint64_t mu[SIZEQ] __attribute__((aligned(32 * NR_LANES), section(".l2")));

static int msb64(uint64_t x) {
  return x == 0 ? 0 : 64 - __builtin_clzll(x);
}

static uint64_t compute_mu(uint64_t mod) {
  int shift = 2 * msb64(mod) + 3;
  __uint128_t num = (__uint128_t)1 << shift;
  return (uint64_t)(num / mod);
}

static void init_data(void) {
  const uint64_t base_q = 1125899906842597ULL;
  for (uint32_t t = 0; t < SIZEQ; ++t) {
    q[t] = base_q - (uint64_t)t * 4096ULL;
    pinv[t] = 1234567ULL + (uint64_t)t * 17ULL;
    mu[t] = compute_mu(q[t]);
    for (uint32_t i = 0; i < N; ++i) {
      src[t][i] = ((uint64_t)i * 1315423911ULL + t * 97ULL) % q[t];
      switched[t][i] = ((uint64_t)i * 2654435761ULL + t * 131ULL) % q[t];
    }
  }
}

int main() {
  printf("=== FHE ApproxModDown final-step synthetic ===\n");
  printf("N=%u sizeQ=%u\n", N, SIZEQ);

  init_data();

  start_timer();
  moddown_step_scalar((uint64_t *)out_s, (const uint64_t *)src,
                      (const uint64_t *)switched, q, pinv, mu, N, SIZEQ);
  stop_timer();
  printf("[scalar-sw-cycles]: %ld\n", get_timer());

  // Same-address vector warm pass; output initialization stays outside the
  // counter window.
  moddown_step_rvv((uint64_t *)out_v, (const uint64_t *)src,
                   (const uint64_t *)switched, q, pinv, mu, N, SIZEQ);
  for (uint32_t t = 0; t < SIZEQ; ++t)
    for (uint32_t i = 0; i < N; ++i) out_v[t][i] = 0;

  HW_CNT_READY;
  start_timer();
  moddown_step_rvv((uint64_t *)out_v, (const uint64_t *)src,
                   (const uint64_t *)switched, q, pinv, mu, N, SIZEQ);
  stop_timer();
  HW_CNT_NOT_READY;
  asm volatile("fence" ::: "memory");
  printf("[sw-cycles]: %ld\n", get_timer());

  for (uint32_t t = 0; t < SIZEQ; ++t) {
    for (uint32_t i = 0; i < N; ++i) {
      if (out_s[t][i] != out_v[t][i]) {
        printf("Mismatch t=%u i=%u s=%lu v=%lu\n",
               t, i, (unsigned long)out_s[t][i], (unsigned long)out_v[t][i]);
        return -1;
      }
    }
  }

  printf("SUCCESS.\n");
  return 0;
}
