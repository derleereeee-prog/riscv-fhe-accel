// Copyright 2026
//
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <stdint.h>

#ifndef FHE_MAX_N
#define FHE_MAX_N 4096
#endif

void ntt_korn_lambiote_vector_static(
    uint32_t p, uint32_t t, uint32_t logt, uint64_t modulus,
    uint64_t *element, const uint64_t *rootOfUnityTable,
    const uint64_t *preconRootOfUnityTable);

void intt_pease_vector_static(uint32_t p, uint64_t modulus, uint64_t *element,
                              const uint64_t *rootOfUnityInverseTable,
                              const uint64_t *preconRootOfUnityInverseTable,
                              uint64_t cycloOrderInv,
                              uint64_t preconCycloOrderInv);
