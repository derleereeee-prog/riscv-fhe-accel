#include "raw_qp_rescale_rvv.h"

#include <riscv_vector.h>
#if defined(CHAM_A2_LAZY_DIFFERENCE) && (!defined(CHAM_A2_SHOUP) || !defined(CHAM_A2_GROUP2))
#error "CHAM_A2_LAZY_DIFFERENCE requires group2 Shoup"
#endif
#ifdef CHAM_A2_SHOUP
#include "../../../external_repos/ara/apps/fhe_cham_packing/cham_modular_core.h"
#endif
#ifdef CHAM_A2_RESIDENT
#include "../../../external_repos/ara/apps/fhe_moddown_full_branchless_a2/kernel/moddown_vector_core.h"
#endif

#include "../../kernels/pmul/barrett_rvv.h"
#ifdef PUBLIC_CHAM_KERNEL_A2
#include "../../../external_repos/ara/apps/fhe_moddown_full_branchless_a2/kernel/moddown_step.h"
#endif

static uint64_t g_raw_qp_to_q_rvv_calls;
#ifdef CHAM_INVERSE_A2_GROUP2
#include "../../../external_repos/ara/apps/fhe_cham_packing/inverse_a2_group2.h"
cham_inverse_a2_group2_context cham_inverse_a2_group2;
void public_cham_inverse_a2_group2_begin(uint64_t q,uint64_t p,uint64_t inverse,uint64_t precon,uint64_t reciprocal,
 const uint64_t *special,uint64_t *q_storage,uint64_t *output,const uint64_t *c0,unsigned mode) {
 cham_inverse_a2_group2.q=q;cham_inverse_a2_group2.p=p;
 cham_inverse_a2_group2.inverse=inverse;cham_inverse_a2_group2.precon=precon;
 cham_inverse_a2_group2.reciprocal=reciprocal;cham_inverse_a2_group2.special=special;
 cham_inverse_a2_group2.q_storage=q_storage;cham_inverse_a2_group2.output=output;
 cham_inverse_a2_group2.c0=c0;cham_inverse_a2_group2.mode=mode;
 ++g_raw_qp_to_q_rvv_calls;
}
#endif
#ifdef CHAM_INVERSE_A2
#include "../../../external_repos/ara/apps/fhe_cham_packing/ntt_a2_boundary.h"
cham_ntt_a2_context cham_ntt_a2;
void public_cham_a2_inverse_begin(uint64_t q,uint64_t p,uint64_t inverse,uint64_t precon,uint64_t reciprocal,
 const uint64_t *special,uint64_t *output,const uint64_t *c0,unsigned mode) {
 cham_ntt_a2.q=q;cham_ntt_a2.p=p;cham_ntt_a2.inverse=inverse;cham_ntt_a2.precon=precon;
 cham_ntt_a2.reciprocal=reciprocal;
#ifdef CHAM_CENTER_RECIP
 cham_ntt_a2.rounds=0;
#else
 cham_ntt_a2.rounds=(p>>1)/q;
#endif
 cham_ntt_a2.special=special;cham_ntt_a2.output=output;cham_ntt_a2.c0=c0;cham_ntt_a2.mode=mode;
 ++g_raw_qp_to_q_rvv_calls;
}
#endif
#ifdef CHAM_A2_C0
static uint64_t g_raw_a2_c0_work;
uint64_t coefficient_hmvp_raw_a2_c0_work(void) {
#ifdef CHAM_INVERSE_A2_GROUP2
return cham_inverse_a2_group2.c0_work;
#elif defined(CHAM_INVERSE_A2)
return cham_ntt_a2.c0_work;
#else
return g_raw_a2_c0_work;
#endif
}
#endif

static uint64_t barrett_mu(uint64_t q, int* n_shift, int* n7,
                           int* n64, int* n764) {
    const int msb = 64 - __builtin_clzll(q);
    *n_shift = msb - 2;
    *n7 = *n_shift + 7;
    *n64 = 64 - *n_shift;
    *n764 = 64 - *n7;
    return (uint64_t)((((__uint128_t)1) << (2 * msb + 3)) / q);
}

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
                                       ) {
#ifdef CHAM_A2_GROUP2
    for(size_t offset=0;offset<coefficient_count;) {
        size_t vl=__riscv_vsetvl_e64m2(coefficient_count-offset);
        vuint64m2_t retained=__riscv_vle64_v_u64m2(a_q+offset,vl);
        vuint64m2_t special=__riscv_vle64_v_u64m2(a_p+offset,vl);
        vbool32_t positive=__riscv_vmsleu_vx_u64m2_b32(special,p>>1,vl);
        vuint64m2_t magnitude=__riscv_vminu_vv_u64m2(special,__riscv_vrsub_vx_u64m2(special,p,vl),vl);
        vuint64m2_t quotient=__riscv_vmulhu_vx_u64m2(magnitude,center_reciprocal,vl);
#ifdef CHAM_A2_CENTER_NMSAC
        magnitude=__riscv_vnmsac_vx_u64m2(magnitude,q,quotient,vl);
#else
        magnitude=__riscv_vsub_vv_u64m2(magnitude,__riscv_vmul_vx_u64m2(quotient,q,vl),vl);
#endif
        magnitude=__riscv_vminu_vv_u64m2(magnitude,__riscv_vsub_vx_u64m2(magnitude,q,vl),vl);
        vuint64m2_t negative=__riscv_vrsub_vx_u64m2(magnitude,q,vl);
        negative=__riscv_vminu_vv_u64m2(negative,__riscv_vsub_vx_u64m2(negative,q,vl),vl);
        vuint64m2_t centered=__riscv_vmerge_vvm_u64m2(negative,magnitude,positive,vl);
        vuint64m2_t difference=__riscv_vsub_vv_u64m2(retained,centered,vl);
#ifdef CHAM_A2_LAZY_DIFFERENCE
        difference=__riscv_vadd_vx_u64m2(difference,q,vl);
#else
        difference=__riscv_vminu_vv_u64m2(difference,__riscv_vadd_vx_u64m2(difference,q,vl),vl);
#endif
        vuint64m2_t estimate=__riscv_vmulhu_vx_u64m2(difference,scale_precon,vl);
        vuint64m2_t low=__riscv_vmul_vx_u64m2(difference,scale_inverse,vl);
#ifdef CHAM_A2_NMSAC
        vuint64m2_t result=__riscv_vnmsac_vx_u64m2(low,q,estimate,vl);
#else
        vuint64m2_t result=__riscv_vsub_vv_u64m2(low,__riscv_vmul_vx_u64m2(estimate,q,vl),vl);
#endif
        result=__riscv_vminu_vv_u64m2(result,__riscv_vsub_vx_u64m2(result,q,vl),vl);
        if(c0) {
            result=__riscv_vadd_vv_u64m2(result,__riscv_vle64_v_u64m2(c0+offset,vl),vl);
#ifdef CHAM_MIN_TAIL
            result=__riscv_vminu_vv_u64m2(result,__riscv_vsub_vx_u64m2(result,q,vl),vl);
#else
            vbool32_t ge=__riscv_vmsgeu_vx_u64m2_b32(result,q,vl);
            result=__riscv_vsub_vx_u64m2_mu(ge,result,result,q,vl);
#endif
            g_raw_a2_c0_work+=vl;
        }
        __riscv_vse64_v_u64m2(output+offset,result,vl);
        offset+=vl;
    }
    ++g_raw_qp_to_q_rvv_calls;
#else
    const uint64_t half_p = p >> 1;
    const uint64_t reduction_rounds = half_p / q;
#if defined(CHAM_A2_RESIDENT) && !defined(CHAM_A2_SHOUP)
    int n_shift, n7, n64, n764;
    const uint64_t mu=barrett_mu(q,&n_shift,&n7,&n64,&n764);
#endif

    for (size_t offset = 0; offset < coefficient_count;) {
        const size_t vl = __riscv_vsetvl_e64m1(coefficient_count - offset);
        const vuint64m1_t retained = __riscv_vle64_v_u64m1(a_q + offset, vl);
        const vuint64m1_t special = __riscv_vle64_v_u64m1(a_p + offset, vl);
        const vuint64m1_t modulus = __riscv_vmv_v_x_u64m1(q, vl);
        const vbool64_t positive = __riscv_vmsleu_vx_u64m1_b64(special, half_p, vl);

        /* Reduce abs(center_P(a_P)) modulo q.  Input validation guarantees
         * a_P < p, and the fixed trip count is derived from max |center_P|. */
        vuint64m1_t magnitude = __riscv_vrsub_vx_u64m1(special, p, vl);
#ifdef CHAM_CENTER_MIN
        magnitude = __riscv_vminu_vv_u64m1(magnitude, special, vl);
#else
        magnitude = __riscv_vmerge_vvm_u64m1(magnitude, special, positive, vl);
#endif
#ifdef CHAM_CENTER_RECIP
        vuint64m1_t quotient=__riscv_vmulhu_vx_u64m1(magnitude,center_reciprocal,vl);
        magnitude=__riscv_vsub_vv_u64m1(magnitude,__riscv_vmul_vx_u64m1(quotient,q,vl),vl);
        magnitude=__riscv_vminu_vv_u64m1(magnitude,__riscv_vsub_vx_u64m1(magnitude,q,vl),vl);
#else
        for (uint64_t round = 0; round < reduction_rounds; ++round) {
#ifdef CHAM_CENTER_MIN
            magnitude=__riscv_vminu_vv_u64m1(magnitude,__riscv_vsub_vv_u64m1(magnitude,modulus,vl),vl);
#else
            const vbool64_t ge_q = __riscv_vmsgeu_vv_u64m1_b64(magnitude, modulus, vl);
            magnitude = __riscv_vsub_vv_u64m1_mu(
                ge_q, magnitude, magnitude, modulus, vl);
#endif
        }
#endif

        vuint64m1_t negative_centered = __riscv_vrsub_vx_u64m1(magnitude, q, vl);
#ifdef CHAM_CENTER_MIN
        negative_centered=__riscv_vminu_vv_u64m1(negative_centered,__riscv_vsub_vv_u64m1(negative_centered,modulus,vl),vl);
#else
        const vbool64_t negative_is_zero =
            __riscv_vmsgeu_vv_u64m1_b64(negative_centered, modulus, vl);
        negative_centered = __riscv_vsub_vv_u64m1_mu(
            negative_is_zero, negative_centered, negative_centered, modulus, vl);
#endif
        const vuint64m1_t centered =
            __riscv_vmerge_vvm_u64m1(negative_centered, magnitude, positive, vl);

#ifdef PUBLIC_CHAM_KERNEL_A2
        // Preserve CHAM centered-P conversion; the imported A2 consumes canonical w_q.
#ifdef CHAM_A2_RESIDENT
        vuint64m1_t difference=__riscv_vsub_vv_u64m1(retained,centered,vl);
        difference=__riscv_vminu_vv_u64m1(difference,__riscv_vadd_vx_u64m1(difference,q,vl),vl);
#ifdef CHAM_A2_SHOUP
        vuint64m1_t result=cham_shoup_product_vx(difference,scale_inverse,scale_precon,q,vl);
#else
        vuint64m1_t result=barrett_vx(difference,scale_inverse,q,mu,n_shift,n7,n64,n764,vl);
#endif
#ifdef CHAM_A2_C0
        if(c0) {
            result=__riscv_vadd_vv_u64m1(result,__riscv_vle64_v_u64m1(c0+offset,vl),vl);
#ifdef CHAM_MIN_TAIL
            result=__riscv_vminu_vv_u64m1(result,__riscv_vsub_vx_u64m1(result,q,vl),vl);
#else
            vbool64_t ge=__riscv_vmsgeu_vx_u64m1_b64(result,q,vl);
            result=__riscv_vsub_vx_u64m1_mu(ge,result,result,q,vl);
#endif
            g_raw_a2_c0_work+=vl;
        }
#endif
        __riscv_vse64_v_u64m1(output+offset,result,vl);
#else
        __riscv_vse64_v_u64m1(output + offset, centered, vl);
#endif
#else
        vuint64m1_t difference = __riscv_vadd_vv_u64m1(retained, modulus, vl);
        difference = __riscv_vsub_vv_u64m1(difference, centered, vl);
        const vbool64_t ge_q = __riscv_vmsgeu_vv_u64m1_b64(difference, modulus, vl);
        difference = __riscv_vsub_vv_u64m1_mu(
            ge_q, difference, difference, modulus, vl);
        __riscv_vse64_v_u64m1(output + offset, difference, vl);
#endif
        offset += vl;
    }

#ifndef CHAM_A2_RESIDENT
    int n_shift;
    int n7;
    int n64;
    int n764;
    const uint64_t mu = barrett_mu(q, &n_shift, &n7, &n64, &n764);
#ifdef PUBLIC_CHAM_KERNEL_A2
    moddown_step_rvv(output, a_q, output, &q, &scale_inverse, &mu,
                     (uint32_t)coefficient_count, 1);
#else
    barrett_mul_scalar_rvv_u64m1(output, scale_inverse, coefficient_count,
                                 q, mu, n_shift, n7, n64, n764);
#endif
#endif
    ++g_raw_qp_to_q_rvv_calls;
#endif
}

uint64_t coefficient_hmvp_raw_qp_to_q_rvv_calls(void) {
    return g_raw_qp_to_q_rvv_calls;
}
