// Copyright 2026
// SPDX-License-Identifier: Apache-2.0

#ifndef MODDOWN_VECTOR_CORE_H
#define MODDOWN_VECTOR_CORE_H
#include <stdint.h>
#include <stddef.h>
#include <riscv_vector.h>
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

  vuint64m1_t q_est;
  if (n7 < 64) {
    q_est = __riscv_vor_vv_u64m1(
        __riscv_vsrl_vx_u64m1(lo2, n7, vl),
        __riscv_vsll_vx_u64m1(hi2, n764, vl), vl);
  } else {
    q_est = __riscv_vsrl_vx_u64m1(hi2, n7 - 64, vl);
  }

  vuint64m1_t q_rnd = __riscv_vmul_vx_u64m1(q_est, q, vl);
  vuint64m1_t res = __riscv_vsub_vv_u64m1(lo_ab, q_rnd, vl);

  /* A2 only: keep A--E from A1 and replace both R/S, T/U Barrett
   * corrections with unsigned subtract-plus-minimum. */
  vuint64m1_t tmp = __riscv_vsub_vx_u64m1(res, q, vl);
  res = __riscv_vminu_vv_u64m1(res, tmp, vl);
  tmp = __riscv_vsub_vx_u64m1(res, q, vl);
  res = __riscv_vminu_vv_u64m1(res, tmp, vl);
  return res;
}

#endif
