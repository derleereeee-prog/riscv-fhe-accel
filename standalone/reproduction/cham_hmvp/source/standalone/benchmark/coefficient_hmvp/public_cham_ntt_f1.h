#ifndef PUBLIC_CHAM_NTT_F1_H
#define PUBLIC_CHAM_NTT_F1_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void public_cham_ntt_stage_fused_rvv(uint64_t *, const uint64_t *, size_t, size_t, uint64_t);
void public_cham_ntt_stage_materialized_rvv(uint64_t *, const uint64_t *, uint64_t *, size_t,
                                            size_t, uint64_t);
void public_cham_ntt_first_rvv(const uint64_t *, uint64_t *, const uint64_t *, const uint64_t *, size_t, uint64_t);
void public_cham_ntt_last_scaled_rvv(uint64_t *, const uint64_t *, const uint64_t *, size_t, uint64_t);
#ifdef __cplusplus
}
#endif
#endif
