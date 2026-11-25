#include "public_cham_kernel4_adapter.h"
#include <stdlib.h>
// Reuse the user's original two-column PRIV assembly unchanged. Tables are
// prepared for coefficient mapping (b=0), rather than evaluation mapping.
#include "../../../external_repos/ara/apps/fhe_auto_wf_priv/kernel/auto_compare.c"
#include "public_cham_priv_scaled.h"
#ifdef CHAM_PRIV_SIGN_FUSED
#include "public_cham_priv_signed_scaled.h"
#ifdef PUBLIC_CHAM_ALLOPT
static uint64_t sign_by_column[4096];
#else
static uint64_t sign_by_column[256];
#endif
#endif
static uint32_t prepared_inverse;
static uint32_t prepared_n;
static uint64_t calls;
#ifdef PUBLIC_CHAM_ARA_SIGN_TABLE
static uint64_t sign_bits[4096];
#endif
uint64_t public_cham_priv_calls(void) { return calls; }
void public_cham_coeff_priv(const uint64_t *in, uint64_t *out, uint32_t n,
                            uint32_t inverse, uint64_t q) {
    if ((n != 256 && n != 4096) || __riscv_vsetvlmax_e64m1() < 8 || in == out) abort();
    if (prepared_inverse != inverse || prepared_n != n) {
        const uint32_t k = modinv(inverse, 2*n);
        automorph_2d_prepare(n, inverse);
        const uint32_t columns=n/R;
        for (uint32_t c0=0; c0<columns; ++c0) {
            uint64_t v=(uint64_t)k*c0;
            column[c0]=v%columns; carry[c0]=(v/columns)&(R-1);
        }
        prepared_inverse=inverse;
        prepared_n=n;
#ifdef PUBLIC_CHAM_ARA_SIGN_TABLE
#ifdef CHAM_PRIV_SIGN_FUSED
        if(n==256
#ifdef PUBLIC_CHAM_ALLOPT
           || n==4096
#endif
        ) {
            for(uint32_t c=0;c<columns;c++) for(uint32_t r=0;r<R;r++) {
                uint64_t i=(uint64_t)r*columns+column[c];
                sign_by_column[c*R+r]=0ULL-(uint64_t)(((i*inverse)&(2*n-1))>=n);
            }
        } else
#endif
        for (uint32_t i=0;i<n;++i)
            sign_bits[i]=0ULL-(uint64_t)((((uint64_t)i*inverse)&(2*n-1))>=n);
#endif
    }
#ifdef CHAM_PRIV_SIGN_FUSED
    if(n==256
#ifdef PUBLIC_CHAM_ALLOPT
           || n==4096
#endif
        ) {
        public_cham_priv_scaled_signed(in,out,n,sign_by_column,q);
        ++calls; return;
    }
#endif
    if (n == 4096) automorph_2d_priv_rvv(in, out, n);
    else public_cham_priv_scaled(in, out, n);
    // Negacyclic coefficient automorphism also needs the sign of X^(k*i).
    for (uint32_t i=0; i<n;) {
        size_t vl=__riscv_vsetvl_e64m1(n-i);
#ifndef PUBLIC_CHAM_ARA_SIGN_TABLE
        vuint64m1_t positions=__riscv_vadd_vx_u64m1(__riscv_vid_v_u64m1(vl),i,vl);
        vuint64m1_t exponent=__riscv_vand_vx_u64m1(__riscv_vmul_vx_u64m1(positions,inverse,vl),2*n-1,vl);
#endif
        vuint64m1_t values=__riscv_vle64_v_u64m1(out+i,vl);
        vuint64m1_t neg=__riscv_vrsub_vx_u64m1(values,q,vl);
        neg=__riscv_vminu_vv_u64m1(neg,__riscv_vsub_vx_u64m1(neg,q,vl),vl);
#ifdef PUBLIC_CHAM_ARA_SIGN_TABLE
        // Express selection as unmasked arithmetic for the Ara slice. LLVM
        // otherwise folds min+merge into a masked min with an old-vd operand.
        vuint64m1_t mask=__riscv_vle64_v_u64m1(sign_bits+i,vl);
        values=__riscv_vxor_vv_u64m1(values,
            __riscv_vand_vv_u64m1(__riscv_vxor_vv_u64m1(values,neg,vl),mask,vl),vl);
#else
        values=__riscv_vmerge_vvm_u64m1(values,neg,__riscv_vmsgeu_vx_u64m1_b64(exponent,n,vl),vl);
#endif
        __riscv_vse64_v_u64m1(out+i,values,vl);
        i+=vl;
    }
    ++calls;
}
