// Copyright 2026
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <stdint.h>

#define OPENFHE_NTT_N 4096
#define OPENFHE_NTT_LOG 12

void ntt_korn_lambiote_vector_u64(uint64_t *element, uint64_t modulus,
                                  const uint64_t *root_of_unity,
                                  const uint64_t *precon_root_of_unity);

void intt_pease_vector_u64(uint64_t *element, uint64_t modulus,
                           const uint64_t *root_of_unity_inverse,
                           const uint64_t *precon_root_of_unity_inverse,
                           uint64_t cyclo_order_inv,
                           uint64_t precon_cyclo_order_inv);
