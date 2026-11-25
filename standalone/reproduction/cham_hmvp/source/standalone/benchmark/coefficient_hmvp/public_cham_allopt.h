#ifndef PUBLIC_CHAM_ALLOPT_H
#define PUBLIC_CHAM_ALLOPT_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Prepared tables only. Each pair stores wa,pa,wb,pb,wc,pc (width each).
 * VL=8; even log2(N); no global context may be used concurrently. */
typedef struct {
    uint32_t n, pairs;
    uint64_t q, inverse_n, inverse_n_precon, inverse_p_precon, reciprocal;
    const uint64_t *forward[6], *inverse[6];
    uint32_t forward_width[6], inverse_width[6];
} public_cham_allopt_plan;
void public_cham_allopt_forward(const public_cham_allopt_plan *, uint64_t *, uint64_t *,
    uint64_t *, uint64_t *, const uint64_t *, const uint64_t *,
    const uint64_t *, const uint64_t *, unsigned);
void public_cham_allopt_inverse(const public_cham_allopt_plan *, uint64_t *, uint64_t *,
    uint64_t, uint64_t, const uint64_t *, uint64_t *, const uint64_t *);
void public_cham_allopt_work(uint64_t *);
void public_cham_allopt_digit(const uint64_t *,uint64_t *,uint32_t,uint64_t,uint64_t);
#ifdef __cplusplus
}
#endif
#endif
