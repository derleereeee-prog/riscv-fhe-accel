#ifndef COEFFICIENT_HMVP_PUBLIC_CHAM_INVERSE_MODDOWN_RVV_H
#define COEFFICIENT_HMVP_PUBLIC_CHAM_INVERSE_MODDOWN_RVV_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// P is already in coefficient form. q_data holds the inverse NTT immediately
// before its final butterfly. Mode 1 finishes all tiles before ModDown; mode 2
// consumes each materialized final tile; mode 3 consumes final values in registers.
void public_cham_inverse_moddown_rvv(uint64_t *q_data, const uint64_t *p_data,
                                     uint64_t *output, const uint64_t *twiddles,
                                     const uint64_t *inverse_twist_and_n, size_t count,
                                     uint64_t q, uint64_t p, uint64_t inverse_p,
                                     unsigned mode);
#ifdef __cplusplus
}
#endif
#endif
