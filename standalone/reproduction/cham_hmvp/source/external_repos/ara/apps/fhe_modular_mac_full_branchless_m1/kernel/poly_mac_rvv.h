#pragma once
/*
 * poly_mac_rvv.h — fused polynomial multiply-accumulate
 *
 * acc[i] = (acc[i] + a[i] * b[i]) mod q,  i in [0, n)
 *
 * Preconditions: acc[i], a[i], b[i] all in [0, q); n_shift < 64 and
 * n_shift + 7 < 128.  The implementation handles the second 128-bit
 * right shift on either side of the 64-bit limb boundary.
 * After each call acc[i] is back in [0, q), so calls can be chained.
 *
 * Implementations (link one):
 *   poly_mac_rvv.o    — RVV 1.0 (-march=rv64gcv)
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void poly_mac_rvv(
        uint64_t       *acc,
        const uint64_t *a,
        const uint64_t *b,
        size_t          n,
        uint64_t q, uint64_t mu,
        int n_shift, int n7, int n64, int n764);

void poly_mac_modmul_rvv(
        uint64_t       *out,
        const uint64_t *a,
        const uint64_t *b,
        size_t          n,
        uint64_t q, uint64_t mu,
        int n_shift, int n7, int n64, int n764);

void poly_mac_modadd_rvv(
        uint64_t       *acc,
        const uint64_t *prod,
        size_t          n,
        uint64_t q);

void poly_mac_diags_held_rvv(
        uint64_t       *acc,
        const uint64_t *diag,
        const uint64_t *b,
        size_t          n,
        size_t          diags,
        uint64_t q, uint64_t mu,
        int n_shift, int n7, int n64, int n764);

#ifdef __cplusplus
}
#endif
