#ifndef PUBLIC_CHAM_WAVEFRONT_RVV_H
#define PUBLIC_CHAM_WAVEFRONT_RVV_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void public_cham_wavefront_last_mac_rvv(uint64_t *, const uint64_t *, const uint64_t *, const uint64_t *,
                                       const uint64_t *, const uint64_t *, uint64_t *, uint64_t *,
                                       const uint64_t *, size_t, uint64_t, unsigned);
#ifdef __cplusplus
}
#endif
#endif
