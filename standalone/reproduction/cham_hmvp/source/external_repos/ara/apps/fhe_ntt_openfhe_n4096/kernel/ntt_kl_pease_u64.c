// Copyright 2026
// SPDX-License-Identifier: Apache-2.0

#include "ntt_kl_pease_u64.h"
#include <riscv_vector.h>

static inline vint64m1_t ara_unsigned_vmulh(vint64m1_t a, vint64m1_t b,
                                             size_t vl) {
  vuint64m1_t au = __riscv_vreinterpret_v_i64m1_u64m1(a);
  vuint64m1_t bu = __riscv_vreinterpret_v_i64m1_u64m1(b);
  return __riscv_vreinterpret_v_u64m1_i64m1(
      __riscv_vmulhu_vv_u64m1(au, bu, vl));
}

/*
 * This app deliberately reuses the exact KL/Pease implementation used by the
 * gem5/OpenFHE path.  The only arithmetic substitution is signed vmulh ->
 * unsigned vmulhu, which is required by Shoup multiplication for the real
 * OpenFHE 49-bit tables.  Layout, stage order, auxiliary buffers, and table
 * indexing remain unchanged.
 */
#define __riscv_vmulh_vv_i64m1 ara_unsigned_vmulh
#include "../../fhe_ntt_kl_pease/kernel/ntt_kl_pease.c"
#undef __riscv_vmulh_vv_i64m1

void ntt_korn_lambiote_vector_u64(uint64_t *element, uint64_t modulus,
                                  const uint64_t *root_of_unity,
                                  const uint64_t *precon_root_of_unity) {
  ntt_korn_lambiote_vector_static(OPENFHE_NTT_N, OPENFHE_NTT_N >> 1,
                                   OPENFHE_NTT_LOG - 1,
                                   modulus, element, root_of_unity,
                                   precon_root_of_unity);
}

void intt_pease_vector_u64(uint64_t *element, uint64_t modulus,
                           const uint64_t *root_of_unity_inverse,
                           const uint64_t *precon_root_of_unity_inverse,
                           uint64_t cyclo_order_inv,
                           uint64_t precon_cyclo_order_inv) {
  intt_pease_vector_static(OPENFHE_NTT_N, modulus, element,
                           root_of_unity_inverse,
                           precon_root_of_unity_inverse, cyclo_order_inv,
                           precon_cyclo_order_inv);
}
