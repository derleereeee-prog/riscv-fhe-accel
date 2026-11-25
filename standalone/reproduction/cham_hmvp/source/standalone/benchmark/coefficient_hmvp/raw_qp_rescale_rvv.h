#ifndef COEFFICIENT_HMVP_RAW_QP_RESCALE_RVV_H
#define COEFFICIENT_HMVP_RAW_QP_RESCALE_RVV_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* One retained Q tower and one special-P tower, both in coefficient order.
 * Computes (a_q - center_P(a_P)) * scale_inverse mod q. */
void coefficient_hmvp_raw_qp_to_q_rvv(const uint64_t* a_q,
                                       const uint64_t* a_p,
                                       uint64_t* output,
                                       size_t coefficient_count,
                                       uint64_t q,
                                       uint64_t p,
                                       uint64_t scale_inverse
#ifdef CHAM_A2_SHOUP
                                       , uint64_t scale_precon
#endif
#ifdef CHAM_CENTER_RECIP
                                       , uint64_t center_reciprocal
#endif
#ifdef CHAM_A2_C0
                                       , const uint64_t *c0
#endif
                                       );

uint64_t coefficient_hmvp_raw_qp_to_q_rvv_calls(void);
#ifdef CHAM_A2_C0
uint64_t coefficient_hmvp_raw_a2_c0_work(void);
#endif

#ifdef __cplusplus
}
#endif

#endif  // COEFFICIENT_HMVP_RAW_QP_RESCALE_RVV_H
