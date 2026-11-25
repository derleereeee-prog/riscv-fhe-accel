#ifndef CHAM_NTT_M1_BOUNDARY_H
#define CHAM_NTT_M1_BOUNDARY_H
#ifdef CHAM_M1_LAZY_ACC
#if !defined(CHAM_INVERSE_LAZY2) || !defined(CHAM_FORWARD_LAZY_M1) || !defined(CHAM_KEY_SHOUP) || !defined(CHAM_M1_GROUP2) || !defined(CHAM_M1_PAIR_ILP) || !defined(CHAM_ELIDE_ZERO)
#error "CHAM_M1_LAZY_ACC requires paired resident Shoup and lazy2 consumer"
#endif
#endif
#include <stdint.h>
#include <stddef.h>
#include <riscv_vector.h>
#include "../fhe_modular_mac_full_branchless_m1/kernel/poly_mac_vector_core.h"
#include "cham_modular_core.h"
typedef struct {
    uint64_t q, mu;
    int n_shift, n7, n64, n764;
    uint64_t *acc[2];
    const uint64_t *key[2];
    unsigned mode;
    uint64_t tiles, coefficient_work;
#ifdef CHAM_M1_PACKED_TILES
    unsigned inverse_packed;
#endif
#ifdef CHAM_ELIDE_ZERO
    unsigned first_term;
    uint64_t first_write_work, accumulate_work;
#endif
#ifdef CHAM_KEY_SHOUP
    const uint64_t *key_precon[2];
#endif
} cham_ntt_m1_context;
extern cham_ntt_m1_context cham_ntt_m1;
void public_cham_mac_prepare_pair(cham_ntt_m1_context *, uint64_t);

static inline __attribute__((always_inline)) void cham_ntt_m1_component(
    unsigned c, size_t offset, vuint64m1_t even, vuint64m1_t odd, size_t vl
#ifdef CHAM_LOCAL_CONTEXT
    , const cham_ntt_m1_context *state, vuint64m1_t q, vuint64m1_t mu
#endif
#ifdef CHAM_FIRST_DISPATCH
    , unsigned first_write
#endif
    ) {
#ifndef CHAM_LOCAL_CONTEXT
#ifdef CHAM_M1_SCALAR_BROADCAST
    // Keep scalar metadata in GPRs: Ara stride-0 vector loads still use VLSU.
    uint64_t scalar_q=cham_ntt_m1.q, scalar_mu=cham_ntt_m1.mu;
    __asm__ volatile("" : "+r"(scalar_q), "+r"(scalar_mu));
    vuint64m1_t q=__riscv_vmv_v_x_u64m1(scalar_q,vl);
    vuint64m1_t mu=__riscv_vmv_v_x_u64m1(scalar_mu,vl);
#else
    vuint64m1_t q=__riscv_vmv_v_x_u64m1(cham_ntt_m1.q,vl);
    vuint64m1_t mu=__riscv_vmv_v_x_u64m1(cham_ntt_m1.mu,vl);
#endif
#endif
#ifdef CHAM_LOCAL_CONTEXT
#define CHAM_M1_STATE (*state)
#else
#define CHAM_M1_STATE cham_ntt_m1
#endif
    for (unsigned parity=0;parity<2;parity++) {
        size_t pos=offset+parity;
        vuint64m1_t lhs=parity?odd:even;
#ifdef CHAM_M1_PACKED_TILES
        pos=offset+parity*vl;
#ifdef CHAM_KEY_PAIR
        vuint64m2_t pair=__riscv_vle64_v_u64m2(CHAM_M1_STATE.key[c]+2*pos,2*vl);
        vuint64m1_t key=__riscv_vget_v_u64m2_u64m1(pair,0);
        vuint64m1_t paired_precon=__riscv_vget_v_u64m2_u64m1(pair,1);
#else
        vuint64m1_t key=__riscv_vle64_v_u64m1(CHAM_M1_STATE.key[c]+pos,vl);
#endif
#ifndef CHAM_ELIDE_ZERO
        vuint64m1_t acc=__riscv_vle64_v_u64m1(CHAM_M1_STATE.acc[c]+pos,vl);
#endif
#else
        vuint64m1_t key=__riscv_vlse64_v_u64m1(CHAM_M1_STATE.key[c]+pos,16,vl);
#ifndef CHAM_ELIDE_ZERO
        vuint64m1_t acc=__riscv_vlse64_v_u64m1(CHAM_M1_STATE.acc[c]+pos,16,vl);
#endif
#endif
#ifdef CHAM_KEY_SHOUP
#ifdef CHAM_KEY_PAIR
        vuint64m1_t precon=paired_precon;
#else
        vuint64m1_t precon=__riscv_vle64_v_u64m1(CHAM_M1_STATE.key_precon[c]+pos,vl);
#endif
        vuint64m1_t product=cham_shoup_product(lhs,key,precon,q,vl);
#else
        vuint64m1_t product=barrett_mul_vl(lhs,key,mu,q,CHAM_M1_STATE.n_shift,
            CHAM_M1_STATE.n7,CHAM_M1_STATE.n64,CHAM_M1_STATE.n764,vl);
#endif
        vuint64m1_t sum=product;
#ifdef CHAM_ELIDE_ZERO
#ifdef CHAM_FIRST_DISPATCH
        if (!first_write) {
#else
        if (!CHAM_M1_STATE.first_term) {
#endif
#ifdef CHAM_M1_PACKED_TILES
        vuint64m1_t acc=__riscv_vle64_v_u64m1(CHAM_M1_STATE.acc[c]+pos,vl);
#else
        vuint64m1_t acc=__riscv_vlse64_v_u64m1(CHAM_M1_STATE.acc[c]+pos,16,vl);
#endif
#endif
        sum=__riscv_vadd_vv_u64m1(acc,product,vl);
        sum=__riscv_vminu_vv_u64m1(sum,__riscv_vsub_vv_u64m1(sum,q,vl),vl);
#ifdef CHAM_ELIDE_ZERO
        }
#endif
#ifdef CHAM_M1_PACKED_TILES
        __riscv_vse64_v_u64m1(CHAM_M1_STATE.acc[c]+pos,sum,vl);
#else
        __riscv_vsse64_v_u64m1(CHAM_M1_STATE.acc[c]+pos,16,sum,vl);
#endif
    }
}
#undef CHAM_M1_STATE
#if defined(CHAM_M1_LOCAL_MODE3) && (!defined(CHAM_M1_GROUP2) || !defined(CHAM_M1_PAIR_ILP) || !defined(CHAM_M1_LAZY_ACC) || defined(CHAM_M1_HOIST_MODULUS))
#error "local mode3 requires paired lazy m2 resident path without modulus hoisting"
#endif
#ifdef CHAM_M1_HOIST_MODULUS
#if !defined(CHAM_M1_GROUP2) || !defined(CHAM_M1_PAIR_ILP) || !defined(CHAM_M1_LAZY_ACC)
#error "hoisted M1 modulus requires paired lazy m2 resident path"
#endif
static inline __attribute__((always_inline)) void cham_ntt_m1_resident_with_modulus(
    size_t offset, vuint64m1_t even, vuint64m1_t odd, size_t vl,
    vuint64m2_t hoisted_q, vuint64m2_t hoisted_q2
#ifdef CHAM_M1_SPECIALIZE_MODE3
    , unsigned specialized_mode3
#endif
    ) {
#elif defined(CHAM_M1_LOCAL_MODE3)
static inline __attribute__((always_inline)) void cham_ntt_m1_resident_with_mode3(
    size_t offset, vuint64m1_t even, vuint64m1_t odd, size_t vl,
    unsigned specialized_mode3) {
#else
static inline __attribute__((always_inline)) void cham_ntt_m1_resident(
    size_t offset, vuint64m1_t even, vuint64m1_t odd, size_t vl) {
#endif
#ifdef CHAM_M1_GROUP2
    const cham_ntt_m1_context state=cham_ntt_m1;
#if defined(CHAM_M1_SPECIALIZE_MODE3) || defined(CHAM_M1_LOCAL_MODE3)
#define CHAM_M1_RESIDENT_MODE (specialized_mode3 ? 3u : state.mode)
#else
#define CHAM_M1_RESIDENT_MODE state.mode
#endif
    size_t vl2=2*vl;
    uint64_t scalar_q=state.q;
#ifdef CHAM_M1_HOIST_MODULUS
    vuint64m2_t q=hoisted_q;
#else
    __asm__ volatile("" : "+r"(scalar_q));
    vuint64m2_t q=__riscv_vmv_v_x_u64m2(scalar_q,vl2);
#endif
    vuint64m2_t lhs=__riscv_vlmul_ext_v_u64m1_u64m2(even);
    lhs=__riscv_vset_v_u64m1_u64m2(lhs,1,odd);
#ifdef CHAM_M1_PAIR_ILP
    // Both components consume the same spectrum but distinct key/acc arrays.
    // Keep their independent Shoup chains live before either store.
    vuint64m2_t k0=__riscv_vle64_v_u64m2(state.key[0]+offset,vl2);
    vuint64m2_t p0=__riscv_vle64_v_u64m2(state.key_precon[0]+offset,vl2);
    vuint64m2_t k1=__riscv_vle64_v_u64m2(state.key[1]+offset,vl2);
    vuint64m2_t p1=__riscv_vle64_v_u64m2(state.key_precon[1]+offset,vl2);
    vuint64m2_t e0=__riscv_vmulhu_vv_u64m2(lhs,p0,vl2);
    vuint64m2_t e1=__riscv_vmulhu_vv_u64m2(lhs,p1,vl2);
    vuint64m2_t r0=__riscv_vmul_vv_u64m2(lhs,k0,vl2);
    vuint64m2_t r1=__riscv_vmul_vv_u64m2(lhs,k1,vl2);
#ifdef CHAM_M1_NMSAC
    r0=__riscv_vnmsac_vv_u64m2(r0,e0,q,vl2);
    r1=__riscv_vnmsac_vv_u64m2(r1,e1,q,vl2);
#else
    r0=__riscv_vsub_vv_u64m2(r0,__riscv_vmul_vv_u64m2(e0,q,vl2),vl2);
    r1=__riscv_vsub_vv_u64m2(r1,__riscv_vmul_vv_u64m2(e1,q,vl2),vl2);
#endif
#ifdef CHAM_M1_LAZY_ACC
    if (CHAM_M1_RESIDENT_MODE != 3) {
#endif
    r0=__riscv_vminu_vv_u64m2(r0,__riscv_vsub_vv_u64m2(r0,q,vl2),vl2);
    r1=__riscv_vminu_vv_u64m2(r1,__riscv_vsub_vv_u64m2(r1,q,vl2),vl2);
#ifdef CHAM_M1_LAZY_ACC
    }
#endif
    if(!state.first_term) {
        vuint64m2_t a0=__riscv_vle64_v_u64m2(state.acc[0]+offset,vl2);
        vuint64m2_t a1=__riscv_vle64_v_u64m2(state.acc[1]+offset,vl2);
        r0=__riscv_vadd_vv_u64m2(a0,r0,vl2);
        r1=__riscv_vadd_vv_u64m2(a1,r1,vl2);
#ifdef CHAM_M1_LAZY_ACC
        vuint64m2_t correction_q=q;
        if (CHAM_M1_RESIDENT_MODE == 3)
#ifdef CHAM_M1_HOIST_MODULUS
            correction_q=hoisted_q2;
#else
            correction_q=__riscv_vmv_v_x_u64m2(2*scalar_q,vl2);
#endif
        r0=__riscv_vminu_vv_u64m2(r0,__riscv_vsub_vv_u64m2(r0,correction_q,vl2),vl2);
        r1=__riscv_vminu_vv_u64m2(r1,__riscv_vsub_vv_u64m2(r1,correction_q,vl2),vl2);
#else
        r0=__riscv_vminu_vv_u64m2(r0,__riscv_vsub_vv_u64m2(r0,q,vl2),vl2);
        r1=__riscv_vminu_vv_u64m2(r1,__riscv_vsub_vv_u64m2(r1,q,vl2),vl2);
#endif
    }
    __riscv_vse64_v_u64m2(state.acc[0]+offset,r0,vl2);
    __riscv_vse64_v_u64m2(state.acc[1]+offset,r1,vl2);
#else
    for(unsigned c=0;c<2;c++) {
        vuint64m2_t key=__riscv_vle64_v_u64m2(state.key[c]+offset,vl2);
        vuint64m2_t precon=__riscv_vle64_v_u64m2(state.key_precon[c]+offset,vl2);
        vuint64m2_t estimate=__riscv_vmulhu_vv_u64m2(lhs,precon,vl2);
        vuint64m2_t low=__riscv_vmul_vv_u64m2(lhs,key,vl2);
#ifdef CHAM_M1_SCALAR
        vuint64m2_t multiple=__riscv_vmul_vx_u64m2(estimate,scalar_q,vl2);
#else
#ifndef CHAM_M1_NMSAC
        vuint64m2_t multiple=__riscv_vmul_vv_u64m2(estimate,q,vl2);
#endif
#endif
#ifdef CHAM_M1_NMSAC
        // RVV vnmsac returns low - estimate*q modulo 2^64.  Shoup's
        // mathematical residual is in [0,2q), so its unsigned bits agree.
        vuint64m2_t product=__riscv_vnmsac_vv_u64m2(low,estimate,q,vl2);
#else
        vuint64m2_t product=__riscv_vsub_vv_u64m2(low,multiple,vl2);
#endif
#ifdef CHAM_M1_SCALAR
        product=__riscv_vminu_vv_u64m2(product,__riscv_vsub_vx_u64m2(product,scalar_q,vl2),vl2);
#else
        product=__riscv_vminu_vv_u64m2(product,__riscv_vsub_vv_u64m2(product,q,vl2),vl2);
#endif
        vuint64m2_t sum=product;
        if(!state.first_term) {
            vuint64m2_t acc=__riscv_vle64_v_u64m2(state.acc[c]+offset,vl2);
            sum=__riscv_vadd_vv_u64m2(acc,product,vl2);
#ifdef CHAM_M1_SCALAR
            sum=__riscv_vminu_vv_u64m2(sum,__riscv_vsub_vx_u64m2(sum,scalar_q,vl2),vl2);
#else
            sum=__riscv_vminu_vv_u64m2(sum,__riscv_vsub_vv_u64m2(sum,q,vl2),vl2);
#endif
        }
        __riscv_vse64_v_u64m2(state.acc[c]+offset,sum,vl2);
    }
#endif // CHAM_M1_PAIR_ILP
#else

#ifdef CHAM_LOCAL_CONTEXT
    const cham_ntt_m1_context state=cham_ntt_m1;
#ifdef CHAM_KEY_SHOUP
    uint64_t scalar_q=state.q;
    __asm__ volatile("" : "+r"(scalar_q));
    vuint64m1_t q=__riscv_vmv_v_x_u64m1(scalar_q,vl);
    vuint64m1_t mu=q;
#else
    uint64_t scalar_q=state.q, scalar_mu=state.mu;
    __asm__ volatile("" : "+r"(scalar_q), "+r"(scalar_mu));
    vuint64m1_t q=__riscv_vmv_v_x_u64m1(scalar_q,vl);
    vuint64m1_t mu=__riscv_vmv_v_x_u64m1(scalar_mu,vl);
#endif
#ifdef CHAM_FIRST_DISPATCH
    if(state.first_term) {
        cham_ntt_m1_component(0,offset,even,odd,vl,&state,q,mu,1);
        cham_ntt_m1_component(1,offset,even,odd,vl,&state,q,mu,1);
    } else {
        cham_ntt_m1_component(0,offset,even,odd,vl,&state,q,mu,0);
        cham_ntt_m1_component(1,offset,even,odd,vl,&state,q,mu,0);
    }
#else
    cham_ntt_m1_component(0,offset,even,odd,vl,&state,q,mu);
    cham_ntt_m1_component(1,offset,even,odd,vl,&state,q,mu);
#endif
#else
    cham_ntt_m1_component(0,offset,even,odd,vl);
    cham_ntt_m1_component(1,offset,even,odd,vl);
#endif
#endif
    ++cham_ntt_m1.tiles;
    cham_ntt_m1.coefficient_work+=4*vl;
#ifdef CHAM_ELIDE_ZERO
    if (cham_ntt_m1.first_term) cham_ntt_m1.first_write_work+=4*vl;
    else cham_ntt_m1.accumulate_work+=4*vl;
#endif
}
#undef CHAM_M1_RESIDENT_MODE
#if defined(CHAM_M1_HOIST_MODULUS) || defined(CHAM_M1_LOCAL_MODE3)
// Keep the ordinary interface for paths that do not own an outer tile loop.
static inline __attribute__((always_inline)) void cham_ntt_m1_resident(
    size_t offset, vuint64m1_t even, vuint64m1_t odd, size_t vl) {
#ifdef CHAM_M1_LOCAL_MODE3
    cham_ntt_m1_resident_with_mode3(offset,even,odd,vl,0);
#else
    uint64_t scalar_q=cham_ntt_m1.q;
    cham_ntt_m1_resident_with_modulus(offset,even,odd,vl,
        __riscv_vmv_v_x_u64m2(scalar_q,2*vl),
        __riscv_vmv_v_x_u64m2(2*scalar_q,2*vl)
#ifdef CHAM_M1_SPECIALIZE_MODE3
        ,0
#endif
        );
#endif
}
#endif
static inline __attribute__((always_inline)) void cham_ntt_m1_materialized(
    const uint64_t *spectrum, size_t offset, size_t vl) {
    vuint64m1_t even=__riscv_vlse64_v_u64m1(spectrum+offset,16,vl);
    vuint64m1_t odd=__riscv_vlse64_v_u64m1(spectrum+offset+1,16,vl);
    cham_ntt_m1_resident(offset,even,odd,vl);
}
#endif
