#ifndef PUBLIC_CHAM_MAC_RVV_H
#define PUBLIC_CHAM_MAC_RVV_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// Canonical residues; CHAM Q0/Q1/P only. destination may equal lhs or rhs;
// shifted overlapping ranges are unsupported. No full product buffer is created.
void public_cham_mac_rvv(uint64_t *, const uint64_t *, const uint64_t *, size_t, uint64_t);
#ifdef __cplusplus
}
#endif
#endif
