#include "public_cham_kernel4_adapter.h"
#include "public_cham_ara_profile.h"
#include <riscv_vector.h>
#include <stdlib.h>
#if defined(CHAM_H4_INPLACE) && !defined(PUBLIC_CHAM_H4_NATIVE_ORDER)
#error "CHAM_H4_INPLACE requires native-order spectra"
#endif
#include "../../../external_repos/ara/apps/fhe_ntt_openfhe_n4096/kernel/ntt_kl_pease_u64.h"
#include "../../../external_repos/ara/apps/fhe_ntt_kl_pease/kernel/ntt_kl_pease.h"
static uint64_t calls;
uint64_t public_cham_h4_calls(void) { return calls; }
static vuint64m1_t reverse_bits(vuint64m1_t x, unsigned log_n, size_t vl) {
    vuint64m1_t r = __riscv_vmv_v_x_u64m1(0, vl);
    for (unsigned bit = 0; bit < log_n; ++bit) {
        r = __riscv_vor_vv_u64m1(__riscv_vsll_vx_u64m1(r, 1, vl),
                                __riscv_vand_vx_u64m1(x, 1, vl), vl);
        x = __riscv_vsrl_vx_u64m1(x, 1, vl);
    }
    return r;
}
void public_cham_h4_transform(const uint64_t *in, uint64_t *out, uint32_t n, uint64_t q,
                              const uint64_t *roots, const uint64_t *precon,
                              uint64_t inverse_n,
#ifdef CHAM_INVERSE_PRECON
                              uint64_t inverse_precon,
#endif
                              int inverse) {
    if (n != 256 && n != 4096) abort();
    CHAM_PROFILE_MARK(inverse?40:20);
    unsigned log_n = 0;
    for (uint32_t x=n; x>1; x>>=1) ++log_n;
#if defined(PUBLIC_CHAM_ARA_SCALAR_BITREVERSE) && !defined(PUBLIC_CHAM_H4_NATIVE_ORDER)
    if (inverse) {
        for (uint32_t i=0;i<n;++i) {
            uint32_t r=0;
            for (uint32_t x=i,b=0;b<log_n;++b,x>>=1) r=(r<<1)|(x&1);
            out[i]=in[r];
        }
    } else
#endif
#ifdef CHAM_H4_INPLACE
    if (in != out)
#endif
    for (uint32_t i = 0; i < n;) {
        size_t vl = __riscv_vsetvl_e64m1(n-i);
        vuint64m1_t index = __riscv_vadd_vx_u64m1(__riscv_vid_v_u64m1(vl), i, vl);
        vuint64m1_t values =
#ifndef PUBLIC_CHAM_H4_NATIVE_ORDER
            inverse
            ? __riscv_vloxei64_v_u64m1(in, __riscv_vsll_vx_u64m1(reverse_bits(index, log_n, vl), 3, vl), vl)
            :
#endif
              __riscv_vle64_v_u64m1(in+i, vl);
        __riscv_vse64_v_u64m1(out+i, values, vl);
        i += vl;
    }
    CHAM_PROFILE_MARK(inverse?41:21);
    CHAM_PROFILE_MARK(inverse?42:22);
    if (inverse)
        intt_pease_vector_static(n, q, out, roots, precon, inverse_n,

#ifdef CHAM_INVERSE_PRECON
                             inverse_precon);
#else
                             (uint64_t)(((__uint128_t)inverse_n << 64)/q));
#endif
    else {
        ntt_korn_lambiote_vector_static(n, n>>1, log_n-1, q, out, roots, precon);
#ifndef PUBLIC_CHAM_H4_NATIVE_ORDER
        // Convert the imported bit-reversed evaluation format to CHAM natural order.
        for (uint32_t i=1, j=0; i<n; ++i) {
            uint32_t bit=n>>1;
            for (; j&bit; bit>>=1) j^=bit;
            j^=bit;
            if (i<j) { uint64_t tmp=out[i]; out[i]=out[j]; out[j]=tmp; }
        }
#endif
    }
    CHAM_PROFILE_MARK(inverse?43:23);
    ++calls;
}

#ifdef CHAM_H4_M1_BOUNDARY
#include "../../../external_repos/ara/apps/fhe_cham_packing/ntt_m1_boundary.h"
cham_ntt_m1_context cham_ntt_m1;
void public_cham_h4_mac_transform(const uint64_t *in, uint64_t *out, uint32_t n, uint64_t q,
    const uint64_t *roots, const uint64_t *precon, uint64_t inverse_n,
    uint64_t *acc0, uint64_t *acc1, const uint64_t *key0, const uint64_t *key1,
#ifdef CHAM_KEY_SHOUP
    const uint64_t *key_precon0, const uint64_t *key_precon1,
#endif
    unsigned mode) {
    if (mode<1 || mode>3) abort();
    public_cham_mac_prepare_pair(&cham_ntt_m1,q);
    cham_ntt_m1.acc[0]=acc0; cham_ntt_m1.acc[1]=acc1;
    cham_ntt_m1.key[0]=key0; cham_ntt_m1.key[1]=key1;
#ifdef CHAM_KEY_SHOUP
    cham_ntt_m1.key_precon[0]=key_precon0; cham_ntt_m1.key_precon[1]=key_precon1;
#endif
    cham_ntt_m1.mode=mode;
    public_cham_h4_transform(in,out,n,q,roots,precon,inverse_n,
#ifdef CHAM_INVERSE_PRECON
        0,
#endif
        0);
    cham_ntt_m1.mode=0;
}
#endif
