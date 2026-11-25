// Copyright 2026
//
// SPDX-License-Identifier: Apache-2.0

#ifndef FHE_MODDOWN_STEP_H_
#define FHE_MODDOWN_STEP_H_

#include <stddef.h>
#include <stdint.h>

#include <riscv_vector.h>

void moddown_step_scalar(uint64_t *out, const uint64_t *src,
                         const uint64_t *switched, const uint64_t *q,
                         const uint64_t *pinv, const uint64_t *mu,
                         uint32_t n, uint32_t size_q);
void moddown_step_rvv(uint64_t *out, const uint64_t *src,
                      const uint64_t *switched, const uint64_t *q,
                      const uint64_t *pinv, const uint64_t *mu,
                      uint32_t n, uint32_t size_q);

#endif
