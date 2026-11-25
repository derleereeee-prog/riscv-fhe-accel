#ifndef PUBLIC_CHAM_KERNEL4_ADAPTER_H
#define PUBLIC_CHAM_KERNEL4_ADAPTER_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void public_cham_h4_transform(const uint64_t *, uint64_t *, uint32_t, uint64_t,
                              const uint64_t *, const uint64_t *, uint64_t,
#ifdef CHAM_INVERSE_PRECON
                              uint64_t,
#endif
                              int);
#ifdef CHAM_H4_M1_BOUNDARY
void public_cham_h4_mac_transform(const uint64_t *, uint64_t *, uint32_t, uint64_t,
    const uint64_t *, const uint64_t *, uint64_t, uint64_t *, uint64_t *,
    const uint64_t *, const uint64_t *,
#ifdef CHAM_KEY_SHOUP
    const uint64_t *, const uint64_t *,
#endif
    unsigned);
#endif
void public_cham_coeff_priv(const uint64_t *, uint64_t *, uint32_t, uint32_t, uint64_t);
uint64_t public_cham_h4_calls(void);
uint64_t public_cham_priv_calls(void);
uint64_t public_cham_m1_calls(void);
#ifdef __cplusplus
}
#endif
#endif
