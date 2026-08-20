#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 向量模加：out[i] = (a[i] + b[i]) % q，要求 a[i], b[i] < q */
void modadd_rvv_u64(uint64_t *a, const uint64_t *b, uint64_t *out,
                    size_t n, uint64_t q);

/* 向量模减：out[i] = (a[i] - b[i] + q) % q，要求 a[i], b[i] < q */
void modsub_rvv_u64(uint64_t *a, const uint64_t *b, uint64_t *out,
                    size_t n, uint64_t q);

#ifdef __cplusplus
}
#endif
