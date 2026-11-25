#pragma once

#include <stdint.h>

void automorph_scalar(const uint64_t *src, uint64_t *dst, uint32_t n, uint32_t k);
uint32_t automorph_scalar_prepare_u(uint32_t n, uint32_t k);
void automorph_scalar_prepared(const uint64_t *src, uint64_t *dst,
                              uint32_t n, uint32_t u);
void automorph_2d_prepare(uint32_t n, uint32_t k);
void automorph_2d_indexed_rvv(const uint64_t *src, uint64_t *dst, uint32_t n);
void automorph_2d_indexed_s2_rvv(const uint64_t *src, uint64_t *dst, uint32_t n);
void automorph_2d_indexed_s4_rvv(const uint64_t *src, uint64_t *dst, uint32_t n);
void automorph_2d_wavefront_rvv(const uint64_t *src, uint64_t *dst, uint32_t n);
void automorph_2d_priv_rvv(const uint64_t *src, uint64_t *dst, uint32_t n);
void automorph_precomp_rvv(uint64_t *dst, const uint64_t *src,
                           const uint32_t *precomp, uint32_t n);
