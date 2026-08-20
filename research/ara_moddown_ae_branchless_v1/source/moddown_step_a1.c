// Copyright 2026
//
// SPDX-License-Identifier: Apache-2.0

#include "moddown_step.h"

static int msb64_local(uint64_t x) {
  return x == 0 ? 0 : 64 - __builtin_clzll(x);
}

static uint64_t scalar_barrett(uint64_t a, uint64_t b, uint64_t q,
                               uint64_t mu) {
  int msb = msb64_local(q);
  int n_shift = msb - 2;
  int n7 = n_shift + 7;
  __uint128_t prod = (__uint128_t)a * b;
  uint64_t lo = (uint64_t)prod;
  uint64_t hi = (uint64_t)(prod >> 64);
  uint64_t x1 = (lo >> n_shift) | (hi << (64 - n_shift));
  __uint128_t p2 = (__uint128_t)x1 * mu;
  uint64_t p2lo = (uint64_t)p2;
  uint64_t p2hi = (uint64_t)(p2 >> 64);
  uint64_t q_est = (p2lo >> n7) | (p2hi << (64 - n7));
  uint64_t res = lo - (uint64_t)((__uint128_t)q_est * q);
  if (res >= q) res -= q;
  if (res >= q) res -= q;
  return res;
}

void moddown_step_scalar(uint64_t *out, const uint64_t *src,
                         const uint64_t *switched, const uint64_t *q,
                         const uint64_t *pinv, const uint64_t *mu,
                         uint32_t n, uint32_t size_q) {
  for (uint32_t t = 0; t < size_q; ++t) {
    const uint64_t qt = q[t];
    const uint64_t pinvt = pinv[t];
    const uint64_t mut = mu[t];
    const uint64_t *s = src + (size_t)t * n;
    const uint64_t *w = switched + (size_t)t * n;
    uint64_t *o = out + (size_t)t * n;
    for (uint32_t i = 0; i < n; ++i) {
      uint64_t diff = (s[i] >= w[i]) ? (s[i] - w[i]) : (s[i] + qt - w[i]);
      o[i] = scalar_barrett(diff, pinvt, qt, mut);
    }
  }
}

static vuint64m1_t barrett_vx(vuint64m1_t va, uint64_t b, uint64_t q,
                              uint64_t mu, int n_shift, int n7,
                              int n64, int n764, size_t vl) {
  vuint64m1_t hi_ab = __riscv_vmulhu_vx_u64m1(va, b, vl);
  vuint64m1_t lo_ab = __riscv_vmul_vx_u64m1(va, b, vl);

  vuint64m1_t x1 = __riscv_vor_vv_u64m1(
      __riscv_vsrl_vx_u64m1(lo_ab, n_shift, vl),
      __riscv_vsll_vx_u64m1(hi_ab, n64, vl), vl);

  vuint64m1_t hi2 = __riscv_vmulhu_vx_u64m1(x1, mu, vl);
  vuint64m1_t lo2 = __riscv_vmul_vx_u64m1(x1, mu, vl);

  vuint64m1_t q_est = __riscv_vor_vv_u64m1(
      __riscv_vsrl_vx_u64m1(lo2, n7, vl),
      __riscv_vsll_vx_u64m1(hi2, n764, vl), vl);

  vuint64m1_t q_rnd = __riscv_vmul_vx_u64m1(q_est, q, vl);
  vuint64m1_t res = __riscv_vsub_vv_u64m1(lo_ab, q_rnd, vl);

  vbool64_t m = __riscv_vmsgeu_vx_u64m1_b64(res, q, vl);
  res = __riscv_vsub_vx_u64m1_mu(m, res, res, q, vl);
  m = __riscv_vmsgeu_vx_u64m1_b64(res, q, vl);
  res = __riscv_vsub_vx_u64m1_mu(m, res, res, q, vl);
  return res;
}

void moddown_step_rvv(uint64_t *out, const uint64_t *src,
                      const uint64_t *switched, const uint64_t *q,
                      const uint64_t *pinv, const uint64_t *mu,
                      uint32_t n, uint32_t size_q) {
  for (uint32_t t = 0; t < size_q; ++t) {
    const uint64_t qt = q[t];
    const uint64_t pinvt = pinv[t];
    const uint64_t mut = mu[t];
    int msb = msb64_local(qt);
    int n_shift = msb - 2;
    int n7 = n_shift + 7;
    int n64 = 64 - n_shift;
    int n764 = 64 - n7;

    const uint64_t *s = src + (size_t)t * n;
    const uint64_t *w = switched + (size_t)t * n;
    uint64_t *o = out + (size_t)t * n;

    uint32_t i = 0;
    while (i < n) {
      size_t vl = __riscv_vsetvl_e64m1(n - i);
      vuint64m1_t vs = __riscv_vle64_v_u64m1(s + i, vl);
      vuint64m1_t vw = __riscv_vle64_v_u64m1(w + i, vl);
      /* A1 only: replace borrow predicate + masked add with unsigned
       * d = min_u((s-w) mod 2^64, ((s-w)+q) mod 2^64).
       * The Barrett F--U core below is intentionally byte-for-byte source
       * identical to B0. */
      vuint64m1_t diff = __riscv_vsub_vv_u64m1(vs, vw, vl);
      vuint64m1_t diff_q = __riscv_vadd_vx_u64m1(diff, qt, vl);
      diff = __riscv_vminu_vv_u64m1(diff, diff_q, vl);
      vuint64m1_t res = barrett_vx(diff, pinvt, qt, mut, n_shift, n7,
                                   n64, n764, vl);
      __riscv_vse64_v_u64m1(o + i, res, vl);
      i += (uint32_t)vl;
    }
  }
}
