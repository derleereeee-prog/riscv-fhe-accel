#pragma once
/*
 * Barrett modular multiplication — external function declaration.
 *
 * Two implementations share this interface:
 *   barrett_rvv.o    — RVV 1.0 vector implementation (compile with -march=rv64gcv)
 *   barrett_scalar.o — plain scalar C fallback (for baseline benchmarks)
 *
 * Link whichever .o you need; OpenFHE itself is compiled only once.
 *
 * out[i] = (a[i] * b[i]) mod q,  i in [0, n)
 * Constraint: n_shift + 7 < 64  (i.e. GetMSB(q) <= 58)
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void barrett_mul_rvv_u64m1(
        const uint64_t* a,
        const uint64_t* b,
        uint64_t* out,
        size_t n,
        uint64_t q, uint64_t mu,
        int n_shift, int n7, int n64, int n764);

/* Two ciphertext components times one shared plaintext vector.
 *
 * d0[i] = c0[i] * p[i] mod q
 * d1[i] = c1[i] * p[i] mod q
 *
 * The implementation loads each p tile once, then reuses it for both
 * component products. c0/c1 may alias d0/d1, but all inputs for a tile are
 * loaded before either output tile is stored.
 */
void barrett_mul_2comp_rvv_u64m1(
        const uint64_t* c0,
        const uint64_t* c1,
        const uint64_t* p,
        uint64_t* d0,
        uint64_t* d1,
        size_t n,
        uint64_t q, uint64_t mu,
        int n_shift, int n7, int n64, int n764);

/* a[i] = a[i] * b mod q, b is a scalar broadcast across all elements.
 * In-place. Same Barrett parameters as barrett_mul_rvv_u64m1. */
void barrett_mul_scalar_rvv_u64m1(
        uint64_t*  a,
        uint64_t   b,
        size_t     n,
        uint64_t   q, uint64_t mu,
        int n_shift, int n7, int n64, int n764);

#ifdef __cplusplus
}
#endif
