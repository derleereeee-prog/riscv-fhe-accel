// Copyright 2026
// SPDX-License-Identifier: Apache-2.0
#ifndef CHAM_INVERSE_A2_GROUP2_H
#define CHAM_INVERSE_A2_GROUP2_H
#include <stdint.h>
#include <riscv_vector.h>
#if !defined(CHAM_INVERSE_REMAINING_PAIRS_FUSED) || !defined(CHAM_A2_GROUP2) || !defined(CHAM_A2_LAZY_DIFFERENCE) || !defined(CHAM_A2_CENTER_NMSAC) || !defined(CHAM_A2_NMSAC) || !defined(CHAM_MIN_TAIL)
#error "group2 inverse/A2 handoff requires the canonical fused inverse and optimized m2 A2"
#endif
typedef struct {
  uint64_t q,p,inverse,precon,reciprocal;
  const uint64_t *special,*c0;
  uint64_t *q_storage,*output;
  unsigned mode;
  uint64_t p_ready,chunks,work,c0_work,store_work,reload_work;
} cham_inverse_a2_group2_context;
extern cham_inverse_a2_group2_context cham_inverse_a2_group2;
void public_cham_inverse_a2_group2_begin(uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,
    const uint64_t *,uint64_t *,uint64_t *,const uint64_t *,unsigned);

static inline __attribute__((always_inline)) vuint64m2_t cham_inverse_a2_join(
    vuint64m1_t a,vuint64m1_t b) {
  return __riscv_vset_v_u64m1_u64m2(__riscv_vlmul_ext_v_u64m1_u64m2(a),1,b);
}
static inline __attribute__((always_inline)) void cham_inverse_a2_group2_consume(
    size_t off0,size_t off1,vuint64m1_t a,vuint64m1_t b,size_t vl
#ifdef CHAM_INVERSE_A2_CONTEXT_SNAPSHOT
    ,const cham_inverse_a2_group2_context *snapshot
#endif
    ) {
#if defined(CHAM_INVERSE_A2_DRAIN) && !defined(CHAM_INVERSE_A2_INPUT_DRAIN_ONLY)
  __asm__ volatile("fence" : "+vr"(a), "+vr"(b) :: "memory");
#endif
#ifdef CHAM_INVERSE_A2_CONTEXT_SNAPSHOT
  const cham_inverse_a2_group2_context s=*snapshot;
#else
  const cham_inverse_a2_group2_context s=cham_inverse_a2_group2;
#endif
  if(s.mode==1) {
    __riscv_vse64_v_u64m1(s.q_storage+off0,a,vl);
    __riscv_vse64_v_u64m1(s.q_storage+off1,b,vl);
    __asm__ volatile("" ::: "memory");
    a=__riscv_vle64_v_u64m1(s.q_storage+off0,vl);
    b=__riscv_vle64_v_u64m1(s.q_storage+off1,vl);
    cham_inverse_a2_group2.store_work+=2*vl;
    cham_inverse_a2_group2.reload_work+=2*vl;
  }
  vuint64m2_t retained=cham_inverse_a2_join(a,b);
  vuint64m2_t special=cham_inverse_a2_join(
    __riscv_vle64_v_u64m1(s.special+off0,vl),__riscv_vle64_v_u64m1(s.special+off1,vl));
#ifdef CHAM_INVERSE_A2_DRAIN
  __asm__ volatile("fence" : "+vr"(retained), "+vr"(special) :: "memory");
#endif
  size_t vl2=2*vl;
#ifndef CHAM_INVERSE_A2_SIGN_XOR
  vbool32_t positive=__riscv_vmsleu_vx_u64m2_b32(special,s.p>>1,vl2);
#endif
  vuint64m2_t magnitude=__riscv_vminu_vv_u64m2(special,__riscv_vrsub_vx_u64m2(special,s.p,vl2),vl2);
  vuint64m2_t quotient=__riscv_vmulhu_vx_u64m2(magnitude,s.reciprocal,vl2);
  magnitude=__riscv_vnmsac_vx_u64m2(magnitude,s.q,quotient,vl2);
#ifdef CHAM_INVERSE_A2_LAZY_CENTER
  vuint64m2_t negative=__riscv_vrsub_vx_u64m2(magnitude,2*s.q,vl2);
#else
  magnitude=__riscv_vminu_vv_u64m2(magnitude,__riscv_vsub_vx_u64m2(magnitude,s.q,vl2),vl2);
  vuint64m2_t negative=__riscv_vrsub_vx_u64m2(magnitude,s.q,vl2);
  negative=__riscv_vminu_vv_u64m2(negative,__riscv_vsub_vx_u64m2(negative,s.q,vl2),vl2);
#endif
#ifdef CHAM_INVERSE_A2_SIGN_XOR
  // special,p < 2^62: the wrapped difference has bit63 set iff special > p/2.
  vuint64m2_t sign=__riscv_vsrl_vx_u64m2(__riscv_vrsub_vx_u64m2(special,s.p>>1,vl2),63,vl2);
  vuint64m2_t sign_mask=__riscv_vrsub_vx_u64m2(sign,0,vl2);
  vuint64m2_t centered=__riscv_vxor_vv_u64m2(magnitude,
      __riscv_vand_vv_u64m2(__riscv_vxor_vv_u64m2(magnitude,negative,vl2),sign_mask,vl2),vl2);
#else
  vuint64m2_t centered=__riscv_vmerge_vvm_u64m2(negative,magnitude,positive,vl2);
#endif
#ifdef CHAM_INVERSE_A2_LAZY_CENTER
  vuint64m2_t difference=__riscv_vadd_vx_u64m2(__riscv_vsub_vv_u64m2(retained,centered,vl2),2*s.q,vl2);
#else
  vuint64m2_t difference=__riscv_vadd_vx_u64m2(__riscv_vsub_vv_u64m2(retained,centered,vl2),s.q,vl2);
#endif
  vuint64m2_t estimate=__riscv_vmulhu_vx_u64m2(difference,s.precon,vl2);
  vuint64m2_t low=__riscv_vmul_vx_u64m2(difference,s.inverse,vl2);
  vuint64m2_t result=__riscv_vnmsac_vx_u64m2(low,s.q,estimate,vl2);
  result=__riscv_vminu_vv_u64m2(result,__riscv_vsub_vx_u64m2(result,s.q,vl2),vl2);
  if(s.c0) {
    vuint64m2_t c0=cham_inverse_a2_join(__riscv_vle64_v_u64m1(s.c0+off0,vl),__riscv_vle64_v_u64m1(s.c0+off1,vl));
#ifdef CHAM_INVERSE_A2_DRAIN
    __asm__ volatile("fence" : "+vr"(result), "+vr"(c0) :: "memory");
#endif
    result=__riscv_vadd_vv_u64m2(result,c0,vl2);
    result=__riscv_vminu_vv_u64m2(result,__riscv_vsub_vx_u64m2(result,s.q,vl2),vl2);
    cham_inverse_a2_group2.c0_work+=vl2;
  }
#if defined(CHAM_INVERSE_A2_DRAIN) && !defined(CHAM_INVERSE_A2_INPUT_DRAIN_ONLY)
  __asm__ volatile("fence" : "+vr"(result) :: "memory");
#endif
  __riscv_vse64_v_u64m1(s.output+off0,__riscv_vget_v_u64m2_u64m1(result,0),vl);
  __riscv_vse64_v_u64m1(s.output+off1,__riscv_vget_v_u64m2_u64m1(result,1),vl);
  ++cham_inverse_a2_group2.chunks;
  cham_inverse_a2_group2.work+=vl2;
}
#endif
