// Copyright 2026
//
// SPDX-License-Identifier: Apache-2.0

#include "ntt_kl_pease.h"

#include <riscv_vector.h>
#include <stddef.h>
#ifdef CHAM_INVERSE_A2_GROUP2
#include "../../fhe_cham_packing/inverse_a2_group2.h"
#endif

/* Observation-only forward-stage counters.  They are populated only by the
 * Ara V3 trace build and are not consumed by the transform itself. */
uint64_t ara_ntt_forward_stage_start[FHE_MAX_N == 4096 ? 12 : 10];
uint64_t ara_ntt_forward_stage_end[FHE_MAX_N == 4096 ? 12 : 10];
static inline uint64_t ara_ntt_rdcycle(void) {
  uint64_t value;
  asm volatile("rdcycle %0" : "=r"(value));
  return value;
}

#ifdef CHAM_FORWARD_STAGE67_FUSED
extern const uint64_t *cham_stage67_roots_even, *cham_stage67_precon_even;
extern const uint64_t *cham_stage67_roots_odd, *cham_stage67_precon_odd;
static const uint64_t cham_stage67_zip[16] __attribute__((aligned(64))) =
    {0,8,1,9,2,10,3,11,4,12,5,13,6,14,7,15};
#endif

#ifdef CHAM_FORWARD_STAGE45_FUSED
extern const uint64_t *cham_stage45_roots_even, *cham_stage45_precon_even;
extern const uint64_t *cham_stage45_roots_odd, *cham_stage45_precon_odd;
#endif

#ifdef CHAM_FORWARD_STAGE23_FUSED
extern const uint64_t *cham_stage23_roots_even, *cham_stage23_precon_even;
extern const uint64_t *cham_stage23_roots_odd, *cham_stage23_precon_odd;
#endif

#ifdef CHAM_INVERSE_PREPARED_TWIDDLES
extern const uint64_t *cham_inverse_early_roots, *cham_inverse_early_precon;
#endif

#ifdef CHAM_FORWARD_PREPARED_TWIDDLES
/* Fixed VL8 slice context: prepared parameter expansion, not ciphertext state. */
extern const uint64_t *cham_forward_early_roots, *cham_forward_early_precon;
#endif

#ifdef CHAM_FORWARD_SPLIT_OBS
uint64_t cham_forward_split_stamps[6][3];
uint64_t cham_forward_split_count;
static inline uint64_t cham_split_clock(void) {
  uint64_t value;
  asm volatile("rdcycle %0" : "=r"(value) :: "memory");
  return value;
}
#endif

/*
 * The three forward correction sites are deliberately factored only to make
 * the B0/S1/S2/S3 experiment selectable at compile time.  They do not alter
 * the KL/Pease stage loops, loads, tables, ping-pong ownership, or stores.
 *
 * The unsigned min form relies on the caller's canonical input ranges:
 *   C1: H is the non-negative Shoup residual (< 2q),
 *   C2: U,T are canonical (< q), and
 *   C3: U,T are canonical (< q), with q < 2^63.
 */
static inline vint64m1_t ara_ntt_forward_c1(vint64m1_t h,
                                             vint64m1_t q, size_t vl) {
#ifdef NTT_BRANCHLESS_C1
  vint64m1_t tmp = __riscv_vsub_vv_i64m1(h, q, vl);
  return __riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(
      __riscv_vreinterpret_v_i64m1_u64m1(h),
      __riscv_vreinterpret_v_i64m1_u64m1(tmp), vl));
#else
  vbool64_t mask = __riscv_vmsleu_vv_u64m1_b64(
      __riscv_vreinterpret_v_i64m1_u64m1(q),
      __riscv_vreinterpret_v_i64m1_u64m1(h), vl);
  return __riscv_vsub_vv_i64m1_mu(mask, h, h, q, vl);
#endif
}

static inline vint64m1_t ara_ntt_forward_c2(vint64m1_t k,
                                             vint64m1_t q, size_t vl) {
#ifdef NTT_BRANCHLESS_C2
  vint64m1_t tmp = __riscv_vsub_vv_i64m1(k, q, vl);
  return __riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(
      __riscv_vreinterpret_v_i64m1_u64m1(k),
      __riscv_vreinterpret_v_i64m1_u64m1(tmp), vl));
#else
  vbool64_t mask = __riscv_vmsleu_vv_u64m1_b64(
      __riscv_vreinterpret_v_i64m1_u64m1(q),
      __riscv_vreinterpret_v_i64m1_u64m1(k), vl);
  return __riscv_vsub_vv_i64m1_mu(mask, k, k, q, vl);
#endif
}

static inline vint64m1_t ara_ntt_forward_c3(vint64m1_t n,
                                             vint64m1_t q, size_t vl) {
#ifdef NTT_BRANCHLESS_C3
  vint64m1_t tmp = __riscv_vadd_vv_i64m1(n, q, vl);
  return __riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(
      __riscv_vreinterpret_v_i64m1_u64m1(n),
      __riscv_vreinterpret_v_i64m1_u64m1(tmp), vl));
#else
  vbool64_t mask = __riscv_vmsleu_vv_u64m1_b64(
      __riscv_vreinterpret_v_i64m1_u64m1(q),
      __riscv_vreinterpret_v_i64m1_u64m1(n), vl);
  return __riscv_vadd_vv_i64m1_mu(mask, n, n, q, vl);
#endif
}

/* Keep the original disabled expressions, including their scheduling state. */
#ifdef CHAM_FORWARD_NMSAC
#define ARA_NTT_FORWARD_MULTIPLE(E,Q,VL) (E)
#define ARA_NTT_FORWARD_RESIDUAL(F,E,Q,VL) __riscv_vnmsac_vv_i64m1(F,E,Q,VL)
#else
#define ARA_NTT_FORWARD_MULTIPLE(E,Q,VL) __riscv_vmul_vv_i64m1(E,Q,VL)
#define ARA_NTT_FORWARD_RESIDUAL(F,E,Q,VL) __riscv_vsub_vv_i64m1(F,E,VL)
#endif

/* Cross-butterfly ILP V1 changes only the final-loop inner j schedule.  A
 * batch still has exactly one W/W' load; BASE identifies one butterfly within
 * that same batch.  Modes: 0=P0, 1=U2, 2=I2, 3=U4, 4=I4. */
#ifndef NTT_CROSS_BF_MODE
#define NTT_CROSS_BF_MODE 0
#endif

/* Mode 5 is a stage-policy selector for N=4096 closeout experiments.  Bits
 * are forward stage IDs (stage 3 is m=8); I4 takes precedence over I2.  The
 * schedules still only consume butterflies from the current W/W' batch. */
#ifndef NTT_CROSS_BF_I4_STAGE_MASK
#define NTT_CROSS_BF_I4_STAGE_MASK 0u
#endif
#ifndef NTT_CROSS_BF_I2_STAGE_MASK
#define NTT_CROSS_BF_I2_STAGE_MASK 0u
#endif
#ifndef NTT_POINTER_INDUCTION
#define NTT_POINTER_INDUCTION 0
#endif
/* RP2: compile the high-pressure I4 family independently from the parent
 * forward routine.  The helper is called once per W/W' batch, never per
 * butterfly.  It is intentionally opt-in so the frozen schedules retain
 * their original code generation. */
#ifndef NTT_STAGE_FAMILY_ISOLATION
#define NTT_STAGE_FAMILY_ISOLATION 0
#endif

#ifdef CHAM_INVERSE_A2
#include "../../fhe_cham_packing/ntt_a2_boundary.h"
#ifdef CHAM_P2_LOCAL
#define ARA_NTT_A2_MODE a2_state.mode
#define ARA_NTT_A2_CONSUME(OFF,Q,VL) cham_ntt_a2_consume(OFF,Q,VL,&a2_state)
#else
#define ARA_NTT_A2_MODE cham_ntt_a2.mode
#define ARA_NTT_A2_CONSUME(OFF,Q,VL) cham_ntt_a2_consume(OFF,Q,VL)
#endif
#define ARA_NTT_INVERSE_FINAL_STORE(OFF, VALUE) do { \
 size_t off_=(OFF); \
 if(m==1 && ARA_NTT_A2_MODE) { \
   vuint64m1_t q_=__riscv_vreinterpret_v_i64m1_u64m1(VALUE); \
   if(ARA_NTT_A2_MODE==1) { \
    __riscv_vse64_v_u64m1((uint64_t *)output_stage_array+off_,q_,vl); \
    __asm__ volatile("" ::: "memory"); \
    q_=__riscv_vle64_v_u64m1((const uint64_t *)output_stage_array+off_,vl); \
   } \
   ARA_NTT_A2_CONSUME(off_,q_,vl); \
 } else __riscv_vse64_v_i64m1((int64_t *)output_stage_array+off_,VALUE,vl); \
} while(0)
#else
#define ARA_NTT_INVERSE_FINAL_STORE(OFF, VALUE) \
 __riscv_vse64_v_i64m1((int64_t *)output_stage_array+(OFF),VALUE,vl)
#endif

#ifdef CHAM_FORWARD_PACK_STORE
_Static_assert(VLEN == 512, "packed forward store requires e64m1 VLMAX8");
static const uint64_t ara_ntt_zip_index[16] __attribute__((aligned(64))) =
    {0,8,1,9,2,10,3,11,4,12,5,13,6,14,7,15};
static inline __attribute__((always_inline)) void ara_ntt_forward_pair_store(
    int64_t *out, vint64m1_t even, vint64m1_t odd, size_t vl) {
  vuint64m2_t joined=__riscv_vlmul_ext_v_u64m1_u64m2(
      __riscv_vreinterpret_v_i64m1_u64m1(even));
  joined=__riscv_vset_v_u64m1_u64m2(joined,1,
      __riscv_vreinterpret_v_i64m1_u64m1(odd));
  vuint64m2_t index=__riscv_vle64_v_u64m2(ara_ntt_zip_index,2*vl);
  vuint64m2_t packed=__riscv_vrgather_vv_u64m2(joined,index,2*vl);
  __riscv_vse64_v_u64m2((uint64_t *)out,packed,2*vl);
}
#define ARA_NTT_FORWARD_PAIR_STORE(P,P1,K,N,VL) ara_ntt_forward_pair_store(P,K,N,VL)
#else
#define ARA_NTT_FORWARD_PAIR_STORE(P,P1,K,N,VL) do { \
 __riscv_vsse64_v_i64m1(P,16,K,VL); \
 __riscv_vsse64_v_i64m1(P1,16,N,VL); \
} while (0)
#endif

#if defined(CHAM_FORWARD_LAZY_M1) && !defined(CHAM_FORWARD_LAZY)
#error "CHAM_FORWARD_LAZY_M1 requires CHAM_FORWARD_LAZY"
#endif

/* Optional lazy forward keeps every intermediate in [0,2q), then
 * canonicalizes both final outputs before any H4/M1 handoff. */
#ifdef CHAM_FORWARD_LAZY
#if !defined(NTT_BRANCHLESS_C1) || !defined(NTT_BRANCHLESS_C2) || !defined(NTT_BRANCHLESS_C3)
#error "CHAM_FORWARD_LAZY requires unsigned branchless corrections"
#endif
#define ARA_NTT_FORWARD_PRODUCT_C1(H,Q,VL) (H)
#define ARA_NTT_FORWARD_PRODUCT_TMP(H,Q,VL) (H)
#define ARA_NTT_FORWARD_PRODUCT_MIN(H,T,VL) (H)
#define ARA_NTT_FORWARD_RANGE_MOD(Q) v_coef_mod_2q
#ifdef CHAM_FORWARD_LAZY_M1
#if !defined(CHAM_H4_M1_BOUNDARY) || !defined(CHAM_KEY_SHOUP)
#error "CHAM_FORWARD_LAZY_M1 requires resident Shoup boundary"
#endif
#define ARA_NTT_FORWARD_CANON_FINAL(K,N) do { \
 if (m == stopvalue_sft1 && cham_ntt_m1.mode != 3) { \
   (K)=ara_ntt_forward_c1((K),v_coef_mod,vl); \
   (N)=ara_ntt_forward_c1((N),v_coef_mod,vl); \
 } \
} while (0)
#else
#define ARA_NTT_FORWARD_CANON_FINAL(K,N) do { \
 if (m == stopvalue_sft1) { \
   (K)=ara_ntt_forward_c1((K),v_coef_mod,vl); \
   (N)=ara_ntt_forward_c1((N),v_coef_mod,vl); \
 } \
} while (0)
#endif
#else
#define ARA_NTT_FORWARD_PRODUCT_C1(H,Q,VL) ara_ntt_forward_c1(H,Q,VL)
#define ARA_NTT_FORWARD_PRODUCT_TMP(H,Q,VL) __riscv_vsub_vv_i64m1(H,Q,VL)
#define ARA_NTT_FORWARD_PRODUCT_MIN(H,T,VL) __riscv_vminu_vv_u64m1(H,T,VL)
#define ARA_NTT_FORWARD_RANGE_MOD(Q) (Q)
#define ARA_NTT_FORWARD_CANON_FINAL(K,N) do {} while (0)
#endif

#ifdef CHAM_H4_M1_BOUNDARY
#include "../../fhe_cham_packing/ntt_m1_boundary.h"
#define ARA_NTT_FORWARD_FINAL_STORE(BASE, K, N) do { \
    ARA_NTT_FORWARD_CANON_FINAL(K,N); \
    size_t off_ = (BASE) << 1; \
    if (m == stopvalue_sft1 && cham_ntt_m1.mode == 3) { \
        cham_ntt_m1_resident(off_, __riscv_vreinterpret_v_i64m1_u64m1(K), \
                            __riscv_vreinterpret_v_i64m1_u64m1(N), vl); \
    } else { \
        ARA_NTT_FORWARD_PAIR_STORE((int64_t *)&output_stage_array[off_],(int64_t *)&output_stage_array[off_+1],K,N,vl); \
        if (m == stopvalue_sft1 && cham_ntt_m1.mode == 2) \
            cham_ntt_m1_materialized(output_stage_array,off_,vl); \
    } \
} while (0)
#else
#define ARA_NTT_FORWARD_FINAL_STORE(BASE, K, N) do { \
    ARA_NTT_FORWARD_CANON_FINAL(K,N); \
    ARA_NTT_FORWARD_PAIR_STORE((int64_t *)&output_stage_array[(BASE)<<1],(int64_t *)&output_stage_array[((BASE)<<1)+1],K,N,vl); \
} while (0)
#endif

#define ARA_NTT_FORWARD_BF_SERIAL(BASE)                                      \
  do {                                                                        \
    uint64_t ara_base_ = (BASE);                                              \
    vint64m1_t ara_u_ = __riscv_vle64_v_i64m1(                               \
        (const int64_t *)&input_stage_array[ara_base_], vl);                 \
    vint64m1_t ara_v_ = __riscv_vle64_v_i64m1(                               \
        (const int64_t *)&input_stage_array[ara_base_ + stopvalue_sft1], vl);\
    vint64m1_t ara_e_ = __riscv_vmulh_vv_i64m1(ara_v_, v_precomp_aux, vl);   \
    vint64m1_t ara_f_ = __riscv_vmul_vv_i64m1(ara_v_, v_S, vl);              \
    ara_e_ = ARA_NTT_FORWARD_MULTIPLE(ara_e_, v_coef_mod, vl);                  \
    ara_v_ = ARA_NTT_FORWARD_RESIDUAL(ara_f_, ara_e_, v_coef_mod, vl);                      \
    ara_v_ = ARA_NTT_FORWARD_PRODUCT_C1(ara_v_, v_coef_mod, vl);                     \
    vint64m1_t ara_k_ = __riscv_vadd_vv_i64m1(ara_u_, ara_v_, vl);           \
    ara_k_ = ara_ntt_forward_c2(ara_k_, ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod), vl);                     \
    vint64m1_t ara_n_ = __riscv_vsub_vv_i64m1(ara_u_, ara_v_, vl);           \
    ara_n_ = ara_ntt_forward_c3(ara_n_, ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod), vl);                     \
    ARA_NTT_FORWARD_FINAL_STORE(ara_base_, ara_k_, ara_n_);                \
  } while (0)

/* I2 is a true two-butterfly wavefront, not two calls to the serial body. */
#define ARA_NTT_FORWARD_BF_I2(BASE0, BASE1)                                  \
  do {                                                                        \
    uint64_t ara_b0_ = (BASE0), ara_b1_ = (BASE1);                           \
    vint64m1_t ara_u0_ = __riscv_vle64_v_i64m1(                              \
        (const int64_t *)&input_stage_array[ara_b0_], vl);                  \
    vint64m1_t ara_v0_ = __riscv_vle64_v_i64m1(                              \
        (const int64_t *)&input_stage_array[ara_b0_ + stopvalue_sft1], vl); \
    vint64m1_t ara_u1_ = __riscv_vle64_v_i64m1(                              \
        (const int64_t *)&input_stage_array[ara_b1_], vl);                  \
    vint64m1_t ara_v1_ = __riscv_vle64_v_i64m1(                              \
        (const int64_t *)&input_stage_array[ara_b1_ + stopvalue_sft1], vl); \
    vint64m1_t ara_e0_ = __riscv_vmulh_vv_i64m1(ara_v0_, v_precomp_aux, vl); \
    vint64m1_t ara_f0_ = __riscv_vmul_vv_i64m1(ara_v0_, v_S, vl);            \
    vint64m1_t ara_e1_ = __riscv_vmulh_vv_i64m1(ara_v1_, v_precomp_aux, vl); \
    vint64m1_t ara_f1_ = __riscv_vmul_vv_i64m1(ara_v1_, v_S, vl);            \
    ara_e0_ = ARA_NTT_FORWARD_MULTIPLE(ara_e0_, v_coef_mod, vl);                \
    ara_e1_ = ARA_NTT_FORWARD_MULTIPLE(ara_e1_, v_coef_mod, vl);                \
    ara_v0_ = ARA_NTT_FORWARD_RESIDUAL(ara_f0_, ara_e0_, v_coef_mod, vl);                   \
    ara_v1_ = ARA_NTT_FORWARD_RESIDUAL(ara_f1_, ara_e1_, v_coef_mod, vl);                   \
    ara_v0_ = ARA_NTT_FORWARD_PRODUCT_C1(ara_v0_, v_coef_mod, vl);                   \
    ara_v1_ = ARA_NTT_FORWARD_PRODUCT_C1(ara_v1_, v_coef_mod, vl);                   \
    vint64m1_t ara_n0_ = __riscv_vsub_vv_i64m1(ara_u0_, ara_v0_, vl);        \
    vint64m1_t ara_k0_ = __riscv_vadd_vv_i64m1(ara_u0_, ara_v0_, vl);        \
    vint64m1_t ara_n1_ = __riscv_vsub_vv_i64m1(ara_u1_, ara_v1_, vl);        \
    vint64m1_t ara_k1_ = __riscv_vadd_vv_i64m1(ara_u1_, ara_v1_, vl);        \
    ara_e0_ = __riscv_vsub_vv_i64m1(ara_k0_,ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod),vl);                \
    ara_v0_ = __riscv_vadd_vv_i64m1(ara_n0_,ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod),vl);                \
    ara_e1_ = __riscv_vsub_vv_i64m1(ara_k1_,ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod),vl);                \
    ara_v1_ = __riscv_vadd_vv_i64m1(ara_n1_,ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod),vl);                \
    ara_k0_ = __riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(    \
        __riscv_vreinterpret_v_i64m1_u64m1(ara_k0_),                         \
        __riscv_vreinterpret_v_i64m1_u64m1(ara_e0_), vl));                   \
    ara_n0_ = __riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(    \
        __riscv_vreinterpret_v_i64m1_u64m1(ara_n0_),                         \
        __riscv_vreinterpret_v_i64m1_u64m1(ara_v0_), vl));                   \
    ara_k1_ = __riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(    \
        __riscv_vreinterpret_v_i64m1_u64m1(ara_k1_),                         \
        __riscv_vreinterpret_v_i64m1_u64m1(ara_e1_), vl));                   \
    ara_n1_ = __riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(    \
        __riscv_vreinterpret_v_i64m1_u64m1(ara_n1_),                         \
        __riscv_vreinterpret_v_i64m1_u64m1(ara_v1_), vl));                   \
    ARA_NTT_FORWARD_PAIR_STORE((int64_t *)&output_stage_array[ara_b0_ << 1],(int64_t *)&output_stage_array[(ara_b0_ << 1)+1],ara_k0_,ara_n0_,vl);                                \
    ARA_NTT_FORWARD_PAIR_STORE((int64_t *)&output_stage_array[ara_b1_ << 1],(int64_t *)&output_stage_array[(ara_b1_ << 1)+1],ara_k1_,ara_n1_,vl);                                \
  } while (0)

/* I4 keeps all four independent butterflies live through the common Shoup
 * chain.  The deliberately explicit names make the register-pressure audit
 * visible in disassembly (rather than hiding it in a helper or array). */
#define ARA_NTT_FORWARD_BF_I4(B0, B1, B2, B3)                                 \
  do {                                                                        \
    uint64_t ara_b0_=(B0), ara_b1_=(B1), ara_b2_=(B2), ara_b3_=(B3);          \
    vint64m1_t ara_u0_=__riscv_vle64_v_i64m1((const int64_t *)&input_stage_array[ara_b0_],vl); \
    vint64m1_t ara_v0_=__riscv_vle64_v_i64m1((const int64_t *)&input_stage_array[ara_b0_+stopvalue_sft1],vl); \
    vint64m1_t ara_u1_=__riscv_vle64_v_i64m1((const int64_t *)&input_stage_array[ara_b1_],vl); \
    vint64m1_t ara_v1_=__riscv_vle64_v_i64m1((const int64_t *)&input_stage_array[ara_b1_+stopvalue_sft1],vl); \
    vint64m1_t ara_u2_=__riscv_vle64_v_i64m1((const int64_t *)&input_stage_array[ara_b2_],vl); \
    vint64m1_t ara_v2_=__riscv_vle64_v_i64m1((const int64_t *)&input_stage_array[ara_b2_+stopvalue_sft1],vl); \
    vint64m1_t ara_u3_=__riscv_vle64_v_i64m1((const int64_t *)&input_stage_array[ara_b3_],vl); \
    vint64m1_t ara_v3_=__riscv_vle64_v_i64m1((const int64_t *)&input_stage_array[ara_b3_+stopvalue_sft1],vl); \
    vint64m1_t ara_e0_=__riscv_vmulh_vv_i64m1(ara_v0_,v_precomp_aux,vl);     \
    vint64m1_t ara_f0_=__riscv_vmul_vv_i64m1(ara_v0_,v_S,vl);                 \
    vint64m1_t ara_e1_=__riscv_vmulh_vv_i64m1(ara_v1_,v_precomp_aux,vl);     \
    vint64m1_t ara_f1_=__riscv_vmul_vv_i64m1(ara_v1_,v_S,vl);                 \
    vint64m1_t ara_e2_=__riscv_vmulh_vv_i64m1(ara_v2_,v_precomp_aux,vl);     \
    vint64m1_t ara_f2_=__riscv_vmul_vv_i64m1(ara_v2_,v_S,vl);                 \
    vint64m1_t ara_e3_=__riscv_vmulh_vv_i64m1(ara_v3_,v_precomp_aux,vl);     \
    vint64m1_t ara_f3_=__riscv_vmul_vv_i64m1(ara_v3_,v_S,vl);                 \
    ara_e0_=ARA_NTT_FORWARD_MULTIPLE(ara_e0_, v_coef_mod, vl);                     \
    ara_e1_=ARA_NTT_FORWARD_MULTIPLE(ara_e1_, v_coef_mod, vl);                     \
    ara_e2_=ARA_NTT_FORWARD_MULTIPLE(ara_e2_, v_coef_mod, vl);                     \
    ara_e3_=ARA_NTT_FORWARD_MULTIPLE(ara_e3_, v_coef_mod, vl);                     \
    ara_v0_=ARA_NTT_FORWARD_RESIDUAL(ara_f0_, ara_e0_, v_coef_mod, vl);                        \
    ara_v1_=ARA_NTT_FORWARD_RESIDUAL(ara_f1_, ara_e1_, v_coef_mod, vl);                        \
    ara_v2_=ARA_NTT_FORWARD_RESIDUAL(ara_f2_, ara_e2_, v_coef_mod, vl);                        \
    ara_v3_=ARA_NTT_FORWARD_RESIDUAL(ara_f3_, ara_e3_, v_coef_mod, vl);                        \
    ara_f0_=ARA_NTT_FORWARD_PRODUCT_TMP(ara_v0_,v_coef_mod,vl);                     \
    ara_f1_=ARA_NTT_FORWARD_PRODUCT_TMP(ara_v1_,v_coef_mod,vl);                     \
    ara_f2_=ARA_NTT_FORWARD_PRODUCT_TMP(ara_v2_,v_coef_mod,vl);                     \
    ara_f3_=ARA_NTT_FORWARD_PRODUCT_TMP(ara_v3_,v_coef_mod,vl);                     \
    ara_v0_=__riscv_vreinterpret_v_u64m1_i64m1(ARA_NTT_FORWARD_PRODUCT_MIN(__riscv_vreinterpret_v_i64m1_u64m1(ara_v0_),__riscv_vreinterpret_v_i64m1_u64m1(ara_f0_),vl)); \
    ara_v1_=__riscv_vreinterpret_v_u64m1_i64m1(ARA_NTT_FORWARD_PRODUCT_MIN(__riscv_vreinterpret_v_i64m1_u64m1(ara_v1_),__riscv_vreinterpret_v_i64m1_u64m1(ara_f1_),vl)); \
    ara_v2_=__riscv_vreinterpret_v_u64m1_i64m1(ARA_NTT_FORWARD_PRODUCT_MIN(__riscv_vreinterpret_v_i64m1_u64m1(ara_v2_),__riscv_vreinterpret_v_i64m1_u64m1(ara_f2_),vl)); \
    ara_v3_=__riscv_vreinterpret_v_u64m1_i64m1(ARA_NTT_FORWARD_PRODUCT_MIN(__riscv_vreinterpret_v_i64m1_u64m1(ara_v3_),__riscv_vreinterpret_v_i64m1_u64m1(ara_f3_),vl)); \
    vint64m1_t ara_n0_=__riscv_vsub_vv_i64m1(ara_u0_,ara_v0_,vl), ara_k0_=__riscv_vadd_vv_i64m1(ara_u0_,ara_v0_,vl); \
    vint64m1_t ara_n1_=__riscv_vsub_vv_i64m1(ara_u1_,ara_v1_,vl), ara_k1_=__riscv_vadd_vv_i64m1(ara_u1_,ara_v1_,vl); \
    vint64m1_t ara_n2_=__riscv_vsub_vv_i64m1(ara_u2_,ara_v2_,vl), ara_k2_=__riscv_vadd_vv_i64m1(ara_u2_,ara_v2_,vl); \
    vint64m1_t ara_n3_=__riscv_vsub_vv_i64m1(ara_u3_,ara_v3_,vl), ara_k3_=__riscv_vadd_vv_i64m1(ara_u3_,ara_v3_,vl); \
    ara_e0_=__riscv_vsub_vv_i64m1(ara_k0_,ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod),vl); ara_f0_=__riscv_vadd_vv_i64m1(ara_n0_,ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod),vl); \
    ara_e1_=__riscv_vsub_vv_i64m1(ara_k1_,ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod),vl); ara_f1_=__riscv_vadd_vv_i64m1(ara_n1_,ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod),vl); \
    ara_e2_=__riscv_vsub_vv_i64m1(ara_k2_,ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod),vl); ara_f2_=__riscv_vadd_vv_i64m1(ara_n2_,ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod),vl); \
    ara_e3_=__riscv_vsub_vv_i64m1(ara_k3_,ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod),vl); ara_f3_=__riscv_vadd_vv_i64m1(ara_n3_,ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod),vl); \
    ara_k0_=__riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(__riscv_vreinterpret_v_i64m1_u64m1(ara_k0_),__riscv_vreinterpret_v_i64m1_u64m1(ara_e0_),vl)); \
    ara_n0_=__riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(__riscv_vreinterpret_v_i64m1_u64m1(ara_n0_),__riscv_vreinterpret_v_i64m1_u64m1(ara_f0_),vl)); \
    ara_k1_=__riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(__riscv_vreinterpret_v_i64m1_u64m1(ara_k1_),__riscv_vreinterpret_v_i64m1_u64m1(ara_e1_),vl)); \
    ara_n1_=__riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(__riscv_vreinterpret_v_i64m1_u64m1(ara_n1_),__riscv_vreinterpret_v_i64m1_u64m1(ara_f1_),vl)); \
    ara_k2_=__riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(__riscv_vreinterpret_v_i64m1_u64m1(ara_k2_),__riscv_vreinterpret_v_i64m1_u64m1(ara_e2_),vl)); \
    ara_n2_=__riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(__riscv_vreinterpret_v_i64m1_u64m1(ara_n2_),__riscv_vreinterpret_v_i64m1_u64m1(ara_f2_),vl)); \
    ara_k3_=__riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(__riscv_vreinterpret_v_i64m1_u64m1(ara_k3_),__riscv_vreinterpret_v_i64m1_u64m1(ara_e3_),vl)); \
    ara_n3_=__riscv_vreinterpret_v_u64m1_i64m1(__riscv_vminu_vv_u64m1(__riscv_vreinterpret_v_i64m1_u64m1(ara_n3_),__riscv_vreinterpret_v_i64m1_u64m1(ara_f3_),vl)); \
    ARA_NTT_FORWARD_PAIR_STORE((int64_t *)&output_stage_array[ara_b0_<<1],(int64_t *)&output_stage_array[(ara_b0_<<1)+1],ara_k0_,ara_n0_,vl); \
    ARA_NTT_FORWARD_PAIR_STORE((int64_t *)&output_stage_array[ara_b1_<<1],(int64_t *)&output_stage_array[(ara_b1_<<1)+1],ara_k1_,ara_n1_,vl); \
    ARA_NTT_FORWARD_PAIR_STORE((int64_t *)&output_stage_array[ara_b2_<<1],(int64_t *)&output_stage_array[(ara_b2_<<1)+1],ara_k2_,ara_n2_,vl); \
    ARA_NTT_FORWARD_PAIR_STORE((int64_t *)&output_stage_array[ara_b3_<<1],(int64_t *)&output_stage_array[(ara_b3_<<1)+1],ara_k3_,ara_n3_,vl); \
  } while (0)

#ifdef CHAM_NTT_STATIC_INDEX
static const uint64_t aux_increment[8]
    __attribute__((aligned(32 * NR_LANES))) = {0,1,2,3,4,5,6,7};
#else
static uint64_t aux_increment[8]
    __attribute__((aligned(32 * NR_LANES), section(".l2")));
#endif
static uint64_t auxiliary_array[FHE_MAX_N]
    __attribute__((aligned(32 * NR_LANES), section(".l2")));

#if NTT_STAGE_FAMILY_ISOLATION
__attribute__((noinline)) static void ara_ntt_forward_i4_batch(
    uint64_t index, uint32_t m, uint32_t stopvalue_sft1,
    uint64_t *input_stage_array, uint64_t *output_stage_array,
    vint64m1_t v_S, vint64m1_t v_precomp_aux, vint64m1_t v_coef_mod,
    size_t vl) {
#ifdef CHAM_FORWARD_LAZY
  vint64m1_t v_coef_mod_2q = __riscv_vadd_vv_i64m1(v_coef_mod,v_coef_mod,vl);
#endif
  uint32_t j = 0;
  for (; j + 3 < (stopvalue_sft1 / m); j += 4)
    ARA_NTT_FORWARD_BF_I4(index + (uint64_t)j * m,
                          index + (uint64_t)(j + 1) * m,
                          index + (uint64_t)(j + 2) * m,
                          index + (uint64_t)(j + 3) * m);
  /* I4 is selected only at stages with reuse >= 4.  Keep this correctness
   * tail so the helper remains safe for any future legal stage mask. */
  for (; j + 1 < (stopvalue_sft1 / m); j += 2)
    ARA_NTT_FORWARD_BF_I2(index + (uint64_t)j * m,
                          index + (uint64_t)(j + 1) * m);
  for (; j < (stopvalue_sft1 / m); ++j)
    ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)j * m);
}
#endif

static uint32_t log2_u32(uint32_t x) {
  uint32_t r = 0;
  while (x > 1) {
    x >>= 1;
    ++r;
  }
  return r;
}

#ifdef CHAM_FORWARD_STAGE01_FUSED
#if !defined(CHAM_FORWARD_LAZY) || !defined(CHAM_FORWARD_NMSAC) || !defined(CHAM_FORWARD_PREPARED_TWIDDLES) || !defined(CHAM_NTT_NO_STAGE_CLOCK) || !defined(CHAM_H4_M1_BOUNDARY)
#error "stage01 fusion requires fixed resident lazy slice recipe"
#endif
static inline __attribute__((always_inline)) vint64m1_t cham_stage01_product(
    vint64m1_t x, vint64m1_t w, vint64m1_t pre, vint64m1_t q, size_t vl) {
    vint64m1_t estimate = __riscv_vmulh_vv_i64m1(x,pre,vl);
    vint64m1_t low = __riscv_vmul_vv_i64m1(x,w,vl);
    return __riscv_vnmsac_vv_i64m1(low,estimate,q,vl);
}
#endif

void ntt_korn_lambiote_vector_static(
    uint32_t p, uint32_t t, uint32_t logt, uint64_t modulus,
    uint64_t *element, const uint64_t *rootOfUnityTable,
    const uint64_t *preconRootOfUnityTable) {
#ifdef CHAM_FORWARD_SPLIT_OBS
  uint64_t split_slot=cham_forward_split_count;
  uint64_t split_start=cham_split_clock(), split_tail=0;
#endif
  (void)t;
  (void)logt;

  uint8_t element_or_aux = 0;
  uint32_t stopvalue_sft1 = p >> 1;
  size_t vl = __riscv_vsetvl_e64m1(p);
  uint32_t log_of_vl = log2_u32((uint32_t)vl);
#ifdef CHAM_FORWARD_LAZY
  if (modulus >= (UINT64_C(1) << 62) || p < 2 * vl) __builtin_trap();
#endif
#ifdef CHAM_FORWARD_LAZY_M1
  if (cham_ntt_m1.mode == 3 && cham_ntt_m1.q != modulus) __builtin_trap();
#endif

  uint64_t *input_stage_array = element;
  uint64_t *output_stage_array = auxiliary_array;
  uint64_t *swap_pointer_aux = 0;

#if !defined(CHAM_NTT_INDEX) && !defined(CHAM_NTT_STATIC_INDEX)
  for (size_t i = 0; i < vl; ++i)
    aux_increment[i] = i;
#endif

  vint64m1_t v_coef_mod = __riscv_vmv_v_x_i64m1((int64_t)modulus, vl);
#ifdef CHAM_FORWARD_LAZY
  vint64m1_t v_coef_mod_2q = __riscv_vmv_v_x_i64m1((int64_t)(2 * modulus), vl);
#endif
  vint64m1_t v_U, v_V;

  vuint64m1_t v_index_1 = __riscv_vmv_v_x_u64m1(1, vl);
#ifdef CHAM_NTT_INDEX
  vuint64m1_t v_index_original = __riscv_vid_v_u64m1(vl);
#else
  vuint64m1_t v_index_original =
      __riscv_vle64_v_u64m1(&aux_increment[0], vl);
#endif
  vuint64m1_t v_index_stage_aux = __riscv_vmv_v_x_u64m1(1, vl);
  vuint64m1_t v_m = __riscv_vmv_v_x_u64m1(2, vl);

  uint32_t m = 1;
  uint32_t ara_stage_id = 0;
#ifndef CHAM_NTT_NO_STAGE_CLOCK
  uint64_t ara_stage_t0 = ara_ntt_rdcycle();
#endif

#ifdef CHAM_FORWARD_STAGE01_FUSED
  if (p != 256 || vl != 8 || cham_ntt_m1.mode != 3) __builtin_trap();
  vint64m1_t w1=__riscv_vmv_v_x_i64m1(rootOfUnityTable[1],vl);
  vint64m1_t p1=__riscv_vmv_v_x_i64m1(preconRootOfUnityTable[1],vl);
  vint64m1_t w2=__riscv_vmv_v_x_i64m1(rootOfUnityTable[2],vl);
  vint64m1_t p2=__riscv_vmv_v_x_i64m1(preconRootOfUnityTable[2],vl);
  vint64m1_t w3=__riscv_vmv_v_x_i64m1(rootOfUnityTable[3],vl);
  vint64m1_t p3=__riscv_vmv_v_x_i64m1(preconRootOfUnityTable[3],vl);
  for (uint32_t b=0; b<p/4; b+=(uint32_t)vl) {
    vint64m1_t u0=__riscv_vle64_v_i64m1((const int64_t *)(element+b),vl);
    vint64m1_t v0=__riscv_vle64_v_i64m1((const int64_t *)(element+b+p/2),vl);
    vint64m1_t u1=__riscv_vle64_v_i64m1((const int64_t *)(element+b+p/4),vl);
    vint64m1_t v1=__riscv_vle64_v_i64m1((const int64_t *)(element+b+3*p/4),vl);
    v0=cham_stage01_product(v0,w1,p1,v_coef_mod,vl);
    v1=cham_stage01_product(v1,w1,p1,v_coef_mod,vl);
    vint64m1_t s0=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(u0,v0,vl),v_coef_mod_2q,vl);
    vint64m1_t d0=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(u0,v0,vl),v_coef_mod_2q,vl);
    vint64m1_t s1=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(u1,v1,vl),v_coef_mod_2q,vl);
    vint64m1_t d1=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(u1,v1,vl),v_coef_mod_2q,vl);
    s1=cham_stage01_product(s1,w2,p2,v_coef_mod,vl);
    d1=cham_stage01_product(d1,w3,p3,v_coef_mod,vl);
    vint64m1_t r0=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(s0,s1,vl),v_coef_mod_2q,vl);
    vint64m1_t r1=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(s0,s1,vl),v_coef_mod_2q,vl);
    vint64m1_t r2=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(d0,d1,vl),v_coef_mod_2q,vl);
    vint64m1_t r3=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(d0,d1,vl),v_coef_mod_2q,vl);
    __riscv_vsse64_v_i64m1((int64_t *)(auxiliary_array+4*b),32,r0,vl);
    __riscv_vsse64_v_i64m1((int64_t *)(auxiliary_array+4*b+1),32,r1,vl);
    __riscv_vsse64_v_i64m1((int64_t *)(auxiliary_array+4*b+2),32,r2,vl);
    __riscv_vsse64_v_i64m1((int64_t *)(auxiliary_array+4*b+3),32,r3,vl);
  }
  m=4;
  ara_stage_id=2;
  element_or_aux=1;
  input_stage_array=auxiliary_array;
  output_stage_array=element;
#ifdef CHAM_FORWARD_STAGE23_FUSED
  w1=__riscv_vle64_v_i64m1((const int64_t *)(cham_forward_early_roots+8),vl);
  p1=__riscv_vle64_v_i64m1((const int64_t *)(cham_forward_early_precon+8),vl);
  w2=__riscv_vle64_v_i64m1((const int64_t *)cham_stage23_roots_even,vl);
  p2=__riscv_vle64_v_i64m1((const int64_t *)cham_stage23_precon_even,vl);
  w3=__riscv_vle64_v_i64m1((const int64_t *)cham_stage23_roots_odd,vl);
  p3=__riscv_vle64_v_i64m1((const int64_t *)cham_stage23_precon_odd,vl);
  for (uint32_t b=0; b<p/4; b+=(uint32_t)vl) {
    vint64m1_t u0=__riscv_vle64_v_i64m1((const int64_t *)(input_stage_array+b),vl);
    vint64m1_t v0=__riscv_vle64_v_i64m1((const int64_t *)(input_stage_array+b+p/2),vl);
    vint64m1_t u1=__riscv_vle64_v_i64m1((const int64_t *)(input_stage_array+b+p/4),vl);
    vint64m1_t v1=__riscv_vle64_v_i64m1((const int64_t *)(input_stage_array+b+3*p/4),vl);
    v0=cham_stage01_product(v0,w1,p1,v_coef_mod,vl);
    v1=cham_stage01_product(v1,w1,p1,v_coef_mod,vl);
    vint64m1_t s0=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(u0,v0,vl),v_coef_mod_2q,vl);
    vint64m1_t d0=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(u0,v0,vl),v_coef_mod_2q,vl);
    vint64m1_t s1=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(u1,v1,vl),v_coef_mod_2q,vl);
    vint64m1_t d1=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(u1,v1,vl),v_coef_mod_2q,vl);
    s1=cham_stage01_product(s1,w2,p2,v_coef_mod,vl);
    d1=cham_stage01_product(d1,w3,p3,v_coef_mod,vl);
    vint64m1_t r0=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(s0,s1,vl),v_coef_mod_2q,vl);
    vint64m1_t r1=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(s0,s1,vl),v_coef_mod_2q,vl);
    vint64m1_t r2=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(d0,d1,vl),v_coef_mod_2q,vl);
    vint64m1_t r3=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(d0,d1,vl),v_coef_mod_2q,vl);
    __riscv_vsse64_v_i64m1((int64_t *)(output_stage_array+4*b),32,r0,vl);
    __riscv_vsse64_v_i64m1((int64_t *)(output_stage_array+4*b+1),32,r1,vl);
    __riscv_vsse64_v_i64m1((int64_t *)(output_stage_array+4*b+2),32,r2,vl);
    __riscv_vsse64_v_i64m1((int64_t *)(output_stage_array+4*b+3),32,r3,vl);
  }
  m=16;
  ara_stage_id=4;
  element_or_aux=0;
  input_stage_array=element;
  output_stage_array=auxiliary_array;
#ifdef CHAM_FORWARD_STAGE45_FUSED
  for (uint32_t pattern=0; pattern<16; pattern+=(uint32_t)vl) {
    w1=__riscv_vle64_v_i64m1((const int64_t *)(rootOfUnityTable+16+pattern),vl);
    p1=__riscv_vle64_v_i64m1((const int64_t *)(preconRootOfUnityTable+16+pattern),vl);
    w2=__riscv_vle64_v_i64m1((const int64_t *)(cham_stage45_roots_even+pattern),vl);
    p2=__riscv_vle64_v_i64m1((const int64_t *)(cham_stage45_precon_even+pattern),vl);
    w3=__riscv_vle64_v_i64m1((const int64_t *)(cham_stage45_roots_odd+pattern),vl);
    p3=__riscv_vle64_v_i64m1((const int64_t *)(cham_stage45_precon_odd+pattern),vl);
  for (uint32_t b=pattern; b<p/4; b+=16) {
    vint64m1_t u0=__riscv_vle64_v_i64m1((const int64_t *)(input_stage_array+b),vl);
    vint64m1_t v0=__riscv_vle64_v_i64m1((const int64_t *)(input_stage_array+b+p/2),vl);
    vint64m1_t u1=__riscv_vle64_v_i64m1((const int64_t *)(input_stage_array+b+p/4),vl);
    vint64m1_t v1=__riscv_vle64_v_i64m1((const int64_t *)(input_stage_array+b+3*p/4),vl);
    v0=cham_stage01_product(v0,w1,p1,v_coef_mod,vl);
    v1=cham_stage01_product(v1,w1,p1,v_coef_mod,vl);
    vint64m1_t s0=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(u0,v0,vl),v_coef_mod_2q,vl);
    vint64m1_t d0=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(u0,v0,vl),v_coef_mod_2q,vl);
    vint64m1_t s1=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(u1,v1,vl),v_coef_mod_2q,vl);
    vint64m1_t d1=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(u1,v1,vl),v_coef_mod_2q,vl);
    s1=cham_stage01_product(s1,w2,p2,v_coef_mod,vl);
    d1=cham_stage01_product(d1,w3,p3,v_coef_mod,vl);
    vint64m1_t r0=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(s0,s1,vl),v_coef_mod_2q,vl);
    vint64m1_t r1=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(s0,s1,vl),v_coef_mod_2q,vl);
    vint64m1_t r2=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(d0,d1,vl),v_coef_mod_2q,vl);
    vint64m1_t r3=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(d0,d1,vl),v_coef_mod_2q,vl);
    __riscv_vsse64_v_i64m1((int64_t *)(output_stage_array+4*b),32,r0,vl);
    __riscv_vsse64_v_i64m1((int64_t *)(output_stage_array+4*b+1),32,r1,vl);
    __riscv_vsse64_v_i64m1((int64_t *)(output_stage_array+4*b+2),32,r2,vl);
    __riscv_vsse64_v_i64m1((int64_t *)(output_stage_array+4*b+3),32,r3,vl);
  }
  }
  m=64;
  ara_stage_id=6;
  element_or_aux=1;
  input_stage_array=auxiliary_array;
  output_stage_array=element;
#ifdef CHAM_FORWARD_STAGE67_FUSED
#ifdef CHAM_M1_LOCAL_MODE3
  if (cham_ntt_m1.q!=modulus || cham_ntt_m1.mode!=3) __builtin_trap();
#endif
#ifdef CHAM_M1_HOIST_MODULUS
  if (cham_ntt_m1.q!=modulus || cham_ntt_m1.mode!=3) __builtin_trap();
  vuint64m2_t m1_q=__riscv_vmv_v_x_u64m2(modulus,2*vl);
  vuint64m2_t m1_q2=__riscv_vmv_v_x_u64m2(2*modulus,2*vl);
#endif
  for (uint32_t b=0; b<p/4; b+=(uint32_t)vl) {
    w1=__riscv_vle64_v_i64m1((const int64_t *)(rootOfUnityTable+64+b),vl);
    p1=__riscv_vle64_v_i64m1((const int64_t *)(preconRootOfUnityTable+64+b),vl);
    w2=__riscv_vle64_v_i64m1((const int64_t *)(cham_stage67_roots_even+b),vl);
    p2=__riscv_vle64_v_i64m1((const int64_t *)(cham_stage67_precon_even+b),vl);
    w3=__riscv_vle64_v_i64m1((const int64_t *)(cham_stage67_roots_odd+b),vl);
    p3=__riscv_vle64_v_i64m1((const int64_t *)(cham_stage67_precon_odd+b),vl);
    vint64m1_t u0=__riscv_vle64_v_i64m1((const int64_t *)(input_stage_array+b),vl);
    vint64m1_t v0=__riscv_vle64_v_i64m1((const int64_t *)(input_stage_array+b+p/2),vl);
    vint64m1_t u1=__riscv_vle64_v_i64m1((const int64_t *)(input_stage_array+b+p/4),vl);
    vint64m1_t v1=__riscv_vle64_v_i64m1((const int64_t *)(input_stage_array+b+3*p/4),vl);
    v0=cham_stage01_product(v0,w1,p1,v_coef_mod,vl);
    v1=cham_stage01_product(v1,w1,p1,v_coef_mod,vl);
    vint64m1_t s0=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(u0,v0,vl),v_coef_mod_2q,vl);
    vint64m1_t d0=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(u0,v0,vl),v_coef_mod_2q,vl);
    vint64m1_t s1=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(u1,v1,vl),v_coef_mod_2q,vl);
    vint64m1_t d1=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(u1,v1,vl),v_coef_mod_2q,vl);
    s1=cham_stage01_product(s1,w2,p2,v_coef_mod,vl);
    d1=cham_stage01_product(d1,w3,p3,v_coef_mod,vl);
    vint64m1_t r0=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(s0,s1,vl),v_coef_mod_2q,vl);
    vint64m1_t r1=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(s0,s1,vl),v_coef_mod_2q,vl);
    vint64m1_t r2=ara_ntt_forward_c2(__riscv_vadd_vv_i64m1(d0,d1,vl),v_coef_mod_2q,vl);
    vint64m1_t r3=ara_ntt_forward_c3(__riscv_vsub_vv_i64m1(d0,d1,vl),v_coef_mod_2q,vl);
    vuint64m2_t ev=__riscv_vlmul_ext_v_u64m1_u64m2(__riscv_vreinterpret_v_i64m1_u64m1(r0));
    ev=__riscv_vset_v_u64m1_u64m2(ev,1,__riscv_vreinterpret_v_i64m1_u64m1(r2));
    vuint64m2_t od=__riscv_vlmul_ext_v_u64m1_u64m2(__riscv_vreinterpret_v_i64m1_u64m1(r1));
    od=__riscv_vset_v_u64m1_u64m2(od,1,__riscv_vreinterpret_v_i64m1_u64m1(r3));
    vuint64m2_t zi=__riscv_vle64_v_u64m2(cham_stage67_zip,2*vl);
    ev=__riscv_vrgather_vv_u64m2(ev,zi,2*vl);
    od=__riscv_vrgather_vv_u64m2(od,zi,2*vl);
#ifdef CHAM_M1_LOCAL_MODE3
    cham_ntt_m1_resident_with_mode3(4*b,__riscv_vget_v_u64m2_u64m1(ev,0),__riscv_vget_v_u64m2_u64m1(od,0),vl,1);
    cham_ntt_m1_resident_with_mode3(4*b+2*vl,__riscv_vget_v_u64m2_u64m1(ev,1),__riscv_vget_v_u64m2_u64m1(od,1),vl,1);
#elif defined(CHAM_M1_HOIST_MODULUS)
    cham_ntt_m1_resident_with_modulus(4*b,__riscv_vget_v_u64m2_u64m1(ev,0),__riscv_vget_v_u64m2_u64m1(od,0),vl,m1_q,m1_q2
#ifdef CHAM_M1_SPECIALIZE_MODE3
      ,1
#endif
      );
    cham_ntt_m1_resident_with_modulus(4*b+2*vl,__riscv_vget_v_u64m2_u64m1(ev,1),__riscv_vget_v_u64m2_u64m1(od,1),vl,m1_q,m1_q2
#ifdef CHAM_M1_SPECIALIZE_MODE3
      ,1
#endif
      );
#else
    cham_ntt_m1_resident(4*b,__riscv_vget_v_u64m2_u64m1(ev,0),__riscv_vget_v_u64m2_u64m1(od,0),vl);
    cham_ntt_m1_resident(4*b+2*vl,__riscv_vget_v_u64m2_u64m1(ev,1),__riscv_vget_v_u64m2_u64m1(od,1),vl);
#endif
  }
  m=p;
  ara_stage_id=8;
  element_or_aux=0;
#endif
#endif
#endif
  vint64m1_t v_S, v_precomp_aux;
  vint64m1_t v_omega_og=__riscv_vle64_v_i64m1((const int64_t *)rootOfUnityTable,vl);
  vint64m1_t v_precomp_og=__riscv_vle64_v_i64m1((const int64_t *)preconRootOfUnityTable,vl);
#else
  vint64m1_t v_S =
      __riscv_vmv_v_x_i64m1((int64_t)rootOfUnityTable[1], vl);
  vint64m1_t v_precomp_aux =
      __riscv_vmv_v_x_i64m1((int64_t)preconRootOfUnityTable[1], vl);

  #if defined(CHAM_FORWARD_EARLY_I4)
    uint32_t early_i=0;
    for(;early_i+8*vl<=p;early_i+=8*vl)
      ARA_NTT_FORWARD_BF_I4(early_i>>1,(early_i>>1)+vl,
                            (early_i>>1)+2*vl,(early_i>>1)+3*vl);
    for(;early_i+4*vl<=p;early_i+=4*vl)
      ARA_NTT_FORWARD_BF_I2(early_i>>1,(early_i>>1)+vl);
    for(;early_i<p;early_i+=2*vl)
      ARA_NTT_FORWARD_BF_SERIAL(early_i>>1);
    #elif defined(CHAM_FORWARD_EARLY_I2)
    uint32_t early_i=0;
    for(;early_i+4*vl<=p;early_i+=4*vl)
      ARA_NTT_FORWARD_BF_I2(early_i>>1,(early_i>>1)+vl);
    for(;early_i<p;early_i+=2*vl)
      ARA_NTT_FORWARD_BF_SERIAL(early_i>>1);
#else
for (uint32_t i = 0; i < p; i += (uint32_t)(vl << 1)) {
    v_U = __riscv_vle64_v_i64m1(
        (const int64_t *)&(input_stage_array[(i >> 1)]), vl);
    v_V = __riscv_vle64_v_i64m1(
        (const int64_t *)&(input_stage_array[(i >> 1) + stopvalue_sft1]),
        vl);

    vint64m1_t v_q = __riscv_vmulh_vv_i64m1(v_V, v_precomp_aux, vl);
    vint64m1_t v_mult = __riscv_vmul_vv_i64m1(v_V, v_S, vl);
    vint64m1_t v_aux = ARA_NTT_FORWARD_MULTIPLE(v_q, v_coef_mod, vl);
    v_V = ARA_NTT_FORWARD_RESIDUAL(v_mult, v_aux, v_coef_mod, vl);
    v_V = ARA_NTT_FORWARD_PRODUCT_C1(v_V, v_coef_mod, vl);

    vint64m1_t v_result_0 = __riscv_vadd_vv_i64m1(v_U, v_V, vl);
    v_result_0 = ara_ntt_forward_c2(v_result_0, ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod), vl);
#ifndef CHAM_FORWARD_PACK_STORE
    __riscv_vsse64_v_i64m1((int64_t *)&(output_stage_array[i]), 16,
                           v_result_0, vl);
#endif

    vint64m1_t v_result_1 = __riscv_vsub_vv_i64m1(v_U, v_V, vl);
    v_result_1 = ara_ntt_forward_c3(v_result_1, ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod), vl);
#ifdef CHAM_FORWARD_PACK_STORE
    ara_ntt_forward_pair_store((int64_t *)&output_stage_array[i],v_result_0,v_result_1,vl);
#else
    __riscv_vsse64_v_i64m1((int64_t *)&(output_stage_array[i + 1]), 16,
                           v_result_1, vl);
#endif
  }
#endif
#ifndef CHAM_NTT_NO_STAGE_CLOCK
  ara_ntt_forward_stage_start[ara_stage_id] = ara_stage_t0;
  ara_ntt_forward_stage_end[ara_stage_id] = ara_ntt_rdcycle();
#endif
  ++ara_stage_id;

  m <<= 1;
  element_or_aux ^= 1;

  vint64m1_t v_omega_og =
      __riscv_vle64_v_i64m1((const int64_t *)&rootOfUnityTable[0], vl);
  vint64m1_t v_precomp_og =
      __riscv_vle64_v_i64m1((const int64_t *)&preconRootOfUnityTable[0], vl);

  swap_pointer_aux = output_stage_array;
  output_stage_array = input_stage_array;
  input_stage_array = swap_pointer_aux;

#endif

  for (; m < (uint32_t)vl; m <<= 1, element_or_aux ^= 1) {
#ifndef CHAM_NTT_NO_STAGE_CLOCK
    ara_stage_t0 = ara_ntt_rdcycle();
#endif
#ifdef CHAM_FORWARD_PREPARED_TWIDDLES
    if (vl != 8 || m > 4) __builtin_trap();
    size_t early_offset = (m == 2 ? 0 : 8);
    v_S = __riscv_vle64_v_i64m1((const int64_t *)(cham_forward_early_roots + early_offset), vl);
    v_precomp_aux = __riscv_vle64_v_i64m1((const int64_t *)(cham_forward_early_precon + early_offset), vl);
#else
    vuint64m1_t v_index =
        __riscv_vand_vv_u64m1(v_index_original, v_index_stage_aux, vl);
    v_index = __riscv_vadd_vv_u64m1(v_index, v_m, vl);

    v_S = __riscv_vreinterpret_v_u64m1_i64m1(__riscv_vrgather_vv_u64m1(
        __riscv_vreinterpret_v_i64m1_u64m1(v_omega_og), v_index, vl));
    v_precomp_aux =
        __riscv_vreinterpret_v_u64m1_i64m1(__riscv_vrgather_vv_u64m1(
            __riscv_vreinterpret_v_i64m1_u64m1(v_precomp_og), v_index, vl));

    v_index_stage_aux =
        __riscv_vsll_vv_u64m1(v_index_stage_aux, v_index_1, vl);
    v_index_stage_aux =
        __riscv_vor_vv_u64m1(v_index_stage_aux, v_index_1, vl);
    v_m = __riscv_vsll_vv_u64m1(v_m, v_index_1, vl);

#endif

    #if defined(CHAM_FORWARD_EARLY_I4)
    uint32_t early_i=0;
    for(;early_i+8*vl<=p;early_i+=8*vl)
      ARA_NTT_FORWARD_BF_I4(early_i>>1,(early_i>>1)+vl,
                            (early_i>>1)+2*vl,(early_i>>1)+3*vl);
    for(;early_i+4*vl<=p;early_i+=4*vl)
      ARA_NTT_FORWARD_BF_I2(early_i>>1,(early_i>>1)+vl);
    for(;early_i<p;early_i+=2*vl)
      ARA_NTT_FORWARD_BF_SERIAL(early_i>>1);
    #elif defined(CHAM_FORWARD_EARLY_I2)
    uint32_t early_i=0;
    for(;early_i+4*vl<=p;early_i+=4*vl)
      ARA_NTT_FORWARD_BF_I2(early_i>>1,(early_i>>1)+vl);
    for(;early_i<p;early_i+=2*vl)
      ARA_NTT_FORWARD_BF_SERIAL(early_i>>1);
#else
for (uint32_t i = 0; i < p; i += (uint32_t)(vl << 1)) {
      v_U = __riscv_vle64_v_i64m1(
          (const int64_t *)&(input_stage_array[(i >> 1)]), vl);
      v_V = __riscv_vle64_v_i64m1(
          (const int64_t *)&(input_stage_array[(i >> 1) + stopvalue_sft1]),
          vl);

      vint64m1_t v_q = __riscv_vmulh_vv_i64m1(v_V, v_precomp_aux, vl);
      vint64m1_t v_mult = __riscv_vmul_vv_i64m1(v_V, v_S, vl);
      vint64m1_t v_aux = ARA_NTT_FORWARD_MULTIPLE(v_q, v_coef_mod, vl);
      v_V = ARA_NTT_FORWARD_RESIDUAL(v_mult, v_aux, v_coef_mod, vl);
      v_V = ARA_NTT_FORWARD_PRODUCT_C1(v_V, v_coef_mod, vl);

      vint64m1_t v_result_0 = __riscv_vadd_vv_i64m1(v_U, v_V, vl);
      v_result_0 = ara_ntt_forward_c2(v_result_0, ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod), vl);

      vint64m1_t v_result_1 = __riscv_vsub_vv_i64m1(v_U, v_V, vl);
      v_result_1 = ara_ntt_forward_c3(v_result_1, ARA_NTT_FORWARD_RANGE_MOD(v_coef_mod), vl);

      ARA_NTT_FORWARD_PAIR_STORE((int64_t *)&(output_stage_array[i]),(int64_t *)&(output_stage_array[i + 1]),v_result_0,v_result_1,vl);
    }
#endif

    swap_pointer_aux = output_stage_array;
    output_stage_array = input_stage_array;
    input_stage_array = swap_pointer_aux;
#ifndef CHAM_NTT_NO_STAGE_CLOCK
    ara_ntt_forward_stage_start[ara_stage_id] = ara_stage_t0;
    ara_ntt_forward_stage_end[ara_stage_id] = ara_ntt_rdcycle();
#endif
    ++ara_stage_id;
  }

  for (; m < p; m <<= 1, element_or_aux ^= 1) {
#ifdef CHAM_FORWARD_SPLIT_OBS
    if (m == stopvalue_sft1) split_tail=cham_split_clock();
#endif
#ifndef CHAM_NTT_NO_STAGE_CLOCK
    ara_stage_t0 = ara_ntt_rdcycle();
#endif
    for (uint32_t i = 0; i < (m >> log_of_vl); i++) {
      uint64_t index = (uint64_t)i << log_of_vl;

      v_S = __riscv_vle64_v_i64m1(
          (const int64_t *)&rootOfUnityTable[index + m], vl);
      v_precomp_aux = __riscv_vle64_v_i64m1(
          (const int64_t *)&preconRootOfUnityTable[index + m], vl);

      uint32_t j = 0;
#if NTT_CROSS_BF_MODE == 0
      for (; j < (stopvalue_sft1 / m); ++j)
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)j * m);
#elif NTT_CROSS_BF_MODE == 1
      for (; j + 1 < (stopvalue_sft1 / m); j += 2) {
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)j * m);
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)(j + 1) * m);
      }
      for (; j < (stopvalue_sft1 / m); ++j)
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)j * m);
#elif NTT_CROSS_BF_MODE == 2
      for (; j + 1 < (stopvalue_sft1 / m); j += 2)
        ARA_NTT_FORWARD_BF_I2(index + (uint64_t)j * m,
                              index + (uint64_t)(j + 1) * m);
      for (; j < (stopvalue_sft1 / m); ++j)
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)j * m);
#elif NTT_CROSS_BF_MODE == 3
      for (; j + 3 < (stopvalue_sft1 / m); j += 4) {
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)j * m);
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)(j + 1) * m);
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)(j + 2) * m);
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)(j + 3) * m);
      }
      for (; j + 1 < (stopvalue_sft1 / m); j += 2) {
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)j * m);
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)(j + 1) * m);
      }
      for (; j < (stopvalue_sft1 / m); ++j)
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)j * m);
#elif NTT_CROSS_BF_MODE == 4
      for (; j + 3 < (stopvalue_sft1 / m); j += 4)
        ARA_NTT_FORWARD_BF_I4(index + (uint64_t)j * m,
                              index + (uint64_t)(j + 1) * m,
                              index + (uint64_t)(j + 2) * m,
                              index + (uint64_t)(j + 3) * m);
      /* Stage8 has exactly two same-W butterflies; Stage9 has one and stays
       * serial.  No tail crosses a W/W' batch boundary. */
      for (; j + 1 < (stopvalue_sft1 / m); j += 2)
        ARA_NTT_FORWARD_BF_I2(index + (uint64_t)j * m,
                              index + (uint64_t)(j + 1) * m);
      for (; j < (stopvalue_sft1 / m); ++j)
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)j * m);
#elif NTT_CROSS_BF_MODE == 5
#if NTT_POINTER_INDUCTION
      /* RP1: the base is consumed immediately and advances once per
       * butterfly.  This preserves the exact address sequence while removing
       * the j*m recurrence and four duplicate base expressions. */
      uint64_t ara_base = index;
      if ((NTT_CROSS_BF_I4_STAGE_MASK >> ara_stage_id) & 1u) {
        for (; j + 3 < (stopvalue_sft1 / m); j += 4, ara_base += 4u * m)
          ARA_NTT_FORWARD_BF_I4(ara_base, ara_base + m, ara_base + 2u * m,
                                ara_base + 3u * m);
        for (; j + 1 < (stopvalue_sft1 / m); j += 2, ara_base += 2u * m)
          ARA_NTT_FORWARD_BF_I2(ara_base, ara_base + m);
      } else if ((NTT_CROSS_BF_I2_STAGE_MASK >> ara_stage_id) & 1u) {
        for (; j + 1 < (stopvalue_sft1 / m); j += 2, ara_base += 2u * m)
          ARA_NTT_FORWARD_BF_I2(ara_base, ara_base + m);
      }
      for (; j < (stopvalue_sft1 / m); ++j, ara_base += m)
        ARA_NTT_FORWARD_BF_SERIAL(ara_base);
#else
#if NTT_STAGE_FAMILY_ISOLATION
      if ((NTT_CROSS_BF_I4_STAGE_MASK >> ara_stage_id) & 1u) {
        ara_ntt_forward_i4_batch(index, m, stopvalue_sft1,
                                 input_stage_array, output_stage_array,
                                 v_S, v_precomp_aux, v_coef_mod, vl);
        j = stopvalue_sft1 / m;
      } else if ((NTT_CROSS_BF_I2_STAGE_MASK >> ara_stage_id) & 1u) {
        for (; j + 1 < (stopvalue_sft1 / m); j += 2)
          ARA_NTT_FORWARD_BF_I2(index + (uint64_t)j * m,
                                index + (uint64_t)(j + 1) * m);
      }
      for (; j < (stopvalue_sft1 / m); ++j)
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)j * m);
#else
      if ((NTT_CROSS_BF_I4_STAGE_MASK >> ara_stage_id) & 1u) {
        for (; j + 3 < (stopvalue_sft1 / m); j += 4)
          ARA_NTT_FORWARD_BF_I4(index + (uint64_t)j * m,
                                index + (uint64_t)(j + 1) * m,
                                index + (uint64_t)(j + 2) * m,
                                index + (uint64_t)(j + 3) * m);
        for (; j + 1 < (stopvalue_sft1 / m); j += 2)
          ARA_NTT_FORWARD_BF_I2(index + (uint64_t)j * m,
                                index + (uint64_t)(j + 1) * m);
      } else if ((NTT_CROSS_BF_I2_STAGE_MASK >> ara_stage_id) & 1u) {
        for (; j + 1 < (stopvalue_sft1 / m); j += 2)
          ARA_NTT_FORWARD_BF_I2(index + (uint64_t)j * m,
                                index + (uint64_t)(j + 1) * m);
      }
      for (; j < (stopvalue_sft1 / m); ++j)
        ARA_NTT_FORWARD_BF_SERIAL(index + (uint64_t)j * m);
#endif
#endif
#else
#error "unsupported NTT_CROSS_BF_MODE"
#endif
    }

    swap_pointer_aux = output_stage_array;
    output_stage_array = input_stage_array;
    input_stage_array = swap_pointer_aux;
#ifndef CHAM_NTT_NO_STAGE_CLOCK
    ara_ntt_forward_stage_start[ara_stage_id] = ara_stage_t0;
    ara_ntt_forward_stage_end[ara_stage_id] = ara_ntt_rdcycle();
#endif
    ++ara_stage_id;
  }

#ifdef CHAM_FORWARD_STAGE01_FUSED
  /* mode3 final outputs were consumed in registers by M1; no spectrum copy. */
  element_or_aux=0;
#endif
  if (element_or_aux) {
    for (uint32_t i = 0; i < p; i += (uint32_t)vl) {
      vint64m1_t v_auxarr =
          __riscv_vle64_v_i64m1((const int64_t *)&(input_stage_array[i]), vl);
      __riscv_vse64_v_i64m1((int64_t *)&element[i], v_auxarr, vl);
    }
  }
#ifdef CHAM_H4_M1_BOUNDARY
  if (cham_ntt_m1.mode == 1)
    for (size_t off=0;off<p;off+=2*vl)
      cham_ntt_m1_materialized(element,off,vl);
#endif
#ifdef CHAM_FORWARD_SPLIT_OBS
  uint64_t split_end=cham_split_clock();
  if(split_slot<6) {
    cham_forward_split_stamps[split_slot][0]=split_start;
    cham_forward_split_stamps[split_slot][1]=split_tail;
    cham_forward_split_stamps[split_slot][2]=split_end;
  }
  ++cham_forward_split_count;
#endif
}

/* Inverse corrections have the same bounds as forward C1/C3:
 * sums and Shoup residuals are in [0,2q), differences in (-q,q).
 * The optional path reuses those corrections without changing butterflies.
 */
#if defined(NTT_INVERSE_BRANCHLESS) && (!defined(NTT_BRANCHLESS_C1) || !defined(NTT_BRANCHLESS_C3))
#error "NTT_INVERSE_BRANCHLESS requires branchless C1 and C3"
#endif
#if defined(CHAM_INVERSE_LAZY) && !defined(NTT_INVERSE_BRANCHLESS)
#error "CHAM_INVERSE_LAZY requires unsigned branchless inverse arithmetic"
#endif
static inline vint64m1_t ara_ntt_inverse_difference(vint64m1_t d, vint64m1_t q, size_t vl) {
#ifdef CHAM_INVERSE_LAZY
  /* Canonical U,V and q<2^63 give 0<U-V+q<2q<2^64.
   * With unsigned mulhu and precon=floor(w*2^64/q), the quotient
   * underestimates by at most one for any x<2^64, so residual<2q.
   * The following Shoup correction restores a canonical stage output. */
  return __riscv_vadd_vv_i64m1(d,q,vl);
#else
  return ara_ntt_forward_c3(d,q,vl);
#endif
}
#ifdef CHAM_INVERSE_NMSAC
#define ARA_NTT_INVERSE_MULTIPLE(E,Q,VL) (E)
#define ARA_NTT_INVERSE_RESIDUAL(F,E,Q,VL) __riscv_vnmsac_vv_i64m1(F,E,Q,VL)
#else
#define ARA_NTT_INVERSE_MULTIPLE(E,Q,VL) __riscv_vmul_vv_i64m1(E,Q,VL)
#define ARA_NTT_INVERSE_RESIDUAL(F,E,Q,VL) __riscv_vsub_vv_i64m1(F,E,VL)
#endif

#ifdef CHAM_INVERSE_LAZY2
#if !defined(CHAM_INVERSE_LAZY) || !defined(CHAM_INVERSE_NORM) || !defined(NTT_INVERSE_BRANCHLESS)
#error "CHAM_INVERSE_LAZY2 requires normalized lazy branchless inverse"
#endif
static inline vint64m1_t ara_ntt_inverse_lazy2_sum(vint64m1_t h,
    vint64m1_t q, vint64m1_t q2, size_t vl, int final) {
  h=ara_ntt_forward_c1(h,q2,vl);
  return final ? ara_ntt_forward_c1(h,q,vl) : h;
}
#define ARA_NTT_INVERSE_PRODUCT_C1(H,Q,VL) ((m == 1) ? ara_ntt_forward_c1(H,Q,VL) : (H))
#define ARA_NTT_INVERSE_SUM_C1(H,Q,VL) ara_ntt_inverse_lazy2_sum(H,Q,v_coef_mod_2q,VL,m == 1)
#define ARA_NTT_INVERSE_RANGE_MOD(Q) v_coef_mod_2q
#else
#define ARA_NTT_INVERSE_PRODUCT_C1(H,Q,VL) ara_ntt_forward_c1(H,Q,VL)
#define ARA_NTT_INVERSE_SUM_C1(H,Q,VL) ara_ntt_forward_c1(H,Q,VL)
#define ARA_NTT_INVERSE_RANGE_MOD(Q) (Q)
#endif

#ifdef CHAM_INVERSE_STAGE01_FUSED
#if !defined(CHAM_INVERSE_NORM) || !defined(CHAM_INVERSE_LAZY2) || !defined(CHAM_INVERSE_NMSAC) || !defined(CHAM_M1_PACKED_TILES)
#error "inverse stage fusion requires normalized lazy packed slice"
#endif
static inline __attribute__((always_inline)) vint64m1_t cham_inverse_pair_product(
    vint64m1_t x, vint64m1_t w, vint64m1_t pre, vint64m1_t q, size_t vl) {
  vint64m1_t estimate=__riscv_vmulh_vv_i64m1(x,pre,vl);
  vint64m1_t low=__riscv_vmul_vv_i64m1(x,w,vl);
  return __riscv_vnmsac_vv_i64m1(low,estimate,q,vl);
}
#endif

#if defined(CHAM_INVERSE_A2_LAZY_Q) && (!defined(CHAM_INVERSE_A2_GROUP2) || !defined(CHAM_INVERSE_A2_CONTEXT_SNAPSHOT))
#error "lazy Q inverse output requires the group2 snapshot consumer"
#endif
#if defined(CHAM_INVERSE_A2_LAZY_Q4) && !defined(CHAM_INVERSE_A2_LAZY_Q)
#error "wide Q sums require lazy Q fused consumer"
#endif
#ifdef CHAM_INVERSE_REMAINING_PAIRS_FUSED
#if !defined(CHAM_INVERSE_STAGE23_FUSED) || !defined(CHAM_INVERSE_PREPARED_TWIDDLES) || defined(CHAM_INVERSE_A2)
#error "remaining inverse pairs require the fixed lazy prepared slice without inverse/A2 handoff"
#endif
static inline __attribute__((always_inline)) void cham_inverse_lazy_pair(
    const uint64_t *input, uint64_t *output, vint64m1_t q, vint64m1_t q2,
    vint64m1_t wa, vint64m1_t pa, vint64m1_t wb, vint64m1_t pb,
    vint64m1_t wc, vint64m1_t pc, size_t vl, int final) {
#ifdef CHAM_INVERSE_A2_CONTEXT_SNAPSHOT
  const cham_inverse_a2_group2_context consumer=cham_inverse_a2_group2;
#endif
#ifdef CHAM_INVERSE_A2_LAZY_Q
  const int canonical_final=final && !consumer.mode;
#else
  const int canonical_final=final;
#endif
  for (uint32_t b=0;b<64;b+=8) {
    vint64m1_t u0=__riscv_vlse64_v_i64m1((const int64_t *)(input+4*b),32,vl);
    vint64m1_t v0=__riscv_vlse64_v_i64m1((const int64_t *)(input+4*b+1),32,vl);
    vint64m1_t u1=__riscv_vlse64_v_i64m1((const int64_t *)(input+4*b+2),32,vl);
    vint64m1_t v1=__riscv_vlse64_v_i64m1((const int64_t *)(input+4*b+3),32,vl);
    vint64m1_t s0=ara_ntt_forward_c1(__riscv_vadd_vv_i64m1(u0,v0,vl),q2,vl);
    vint64m1_t d0=cham_inverse_pair_product(__riscv_vadd_vv_i64m1(__riscv_vsub_vv_i64m1(u0,v0,vl),q2,vl),wa,pa,q,vl);
    vint64m1_t s1=ara_ntt_forward_c1(__riscv_vadd_vv_i64m1(u1,v1,vl),q2,vl);
    vint64m1_t d1=cham_inverse_pair_product(__riscv_vadd_vv_i64m1(__riscv_vsub_vv_i64m1(u1,v1,vl),q2,vl),wb,pb,q,vl);
#ifdef CHAM_INVERSE_A2_LAZY_Q4
    vint64m1_t r0=__riscv_vadd_vv_i64m1(s0,s1,vl);
    vint64m1_t r1=__riscv_vadd_vv_i64m1(d0,d1,vl);
    if (!(final && consumer.mode)) {
      r0=ara_ntt_inverse_lazy2_sum(r0,q,q2,vl,canonical_final);
      r1=ara_ntt_inverse_lazy2_sum(r1,q,q2,vl,canonical_final);
    }
#else
    vint64m1_t r0=ara_ntt_inverse_lazy2_sum(__riscv_vadd_vv_i64m1(s0,s1,vl),q,q2,vl,canonical_final);
    vint64m1_t r1=ara_ntt_inverse_lazy2_sum(__riscv_vadd_vv_i64m1(d0,d1,vl),q,q2,vl,canonical_final);
#endif
    vint64m1_t r2=cham_inverse_pair_product(__riscv_vadd_vv_i64m1(__riscv_vsub_vv_i64m1(s0,s1,vl),q2,vl),wc,pc,q,vl);
    vint64m1_t r3=cham_inverse_pair_product(__riscv_vadd_vv_i64m1(__riscv_vsub_vv_i64m1(d0,d1,vl),q2,vl),wc,pc,q,vl);
    if (canonical_final) { r2=ara_ntt_forward_c1(r2,q,vl); r3=ara_ntt_forward_c1(r3,q,vl); }
#ifdef CHAM_INVERSE_A2_GROUP2
#ifdef CHAM_INVERSE_A2_CONTEXT_SNAPSHOT
    if(final && consumer.mode) {
#else
    if(final && cham_inverse_a2_group2.mode) {
#endif
      cham_inverse_a2_group2_consume(b,b+64,__riscv_vreinterpret_v_i64m1_u64m1(r0),__riscv_vreinterpret_v_i64m1_u64m1(r1),vl
#ifdef CHAM_INVERSE_A2_CONTEXT_SNAPSHOT
        ,&consumer
#endif
        );
      cham_inverse_a2_group2_consume(b+128,b+192,__riscv_vreinterpret_v_i64m1_u64m1(r2),__riscv_vreinterpret_v_i64m1_u64m1(r3),vl
#ifdef CHAM_INVERSE_A2_CONTEXT_SNAPSHOT
        ,&consumer
#endif
        );
      continue;
    }
#endif
    __riscv_vse64_v_i64m1((int64_t *)(output+b),r0,vl);
    __riscv_vse64_v_i64m1((int64_t *)(output+b+64),r1,vl);
    __riscv_vse64_v_i64m1((int64_t *)(output+b+128),r2,vl);
    __riscv_vse64_v_i64m1((int64_t *)(output+b+192),r3,vl);
  }
}
#endif

void intt_pease_vector_static(uint32_t p, uint64_t modulus, uint64_t *element,
                              const uint64_t *rootOfUnityInverseTable,
                              const uint64_t *preconRootOfUnityInverseTable,
                              uint64_t cycloOrderInv,
                              uint64_t preconCycloOrderInv) {
#ifdef CHAM_INVERSE_A2_LAZY_Q4
  if (modulus >= (UINT64_C(1) << 61)) __builtin_trap();
#endif
  uint8_t element_or_aux = 0;
  uint32_t stopvalue_sft1 = p >> 1;
  size_t vl = __riscv_vsetvl_e64m1(p);
  uint32_t log_of_vl = log2_u32((uint32_t)vl);
#ifdef CHAM_INVERSE_LAZY2
  if (modulus >= (UINT64_C(1) << 62) || p < 2 * vl) __builtin_trap();
#endif

#if !defined(CHAM_NTT_INDEX) && !defined(CHAM_NTT_STATIC_INDEX)
  for (size_t i = 0; i < vl; ++i)
    aux_increment[i] = i;
#endif

  uint64_t *input_stage_array = element;
  uint64_t *output_stage_array = auxiliary_array;
  uint64_t *swap_pointer_aux = 0;

  vint64m1_t v_coef_mod = __riscv_vmv_v_x_i64m1((int64_t)modulus, vl);
#ifdef CHAM_INVERSE_LAZY2
  vint64m1_t v_coef_mod_2q = __riscv_vmv_v_x_i64m1((int64_t)(2 * modulus), vl);
#endif
  vint64m1_t v_preconCycloOrderInv =
      __riscv_vmv_v_x_i64m1((int64_t)preconCycloOrderInv, vl);
  vint64m1_t v_cycloOrderInv =
      __riscv_vmv_v_x_i64m1((int64_t)cycloOrderInv, vl);

  vuint64m1_t v_index_1 = __riscv_vmv_v_x_u64m1(1, vl);
#ifdef CHAM_NTT_INDEX
  vuint64m1_t v_index_original = __riscv_vid_v_u64m1(vl);
#else
  vuint64m1_t v_index_original =
      __riscv_vle64_v_u64m1(&aux_increment[0], vl);
#endif
  vuint64m1_t v_index_stage_aux =
      __riscv_vmv_v_x_u64m1((vl >> 1) - 1, vl);
  vuint64m1_t v_m = __riscv_vmv_v_x_u64m1(vl >> 1, vl);

  uint32_t m = p >> 1;

#ifdef CHAM_INVERSE_STAGE01_FUSED
  if (p != 256 || vl != 8 || !cham_ntt_m1.inverse_packed) __builtin_trap();
#ifdef CHAM_INVERSE_PAIR_VL8_INDEXED
  // Byte offsets for logical b+[0..7] in two packed even/odd tiles.
  static const uint64_t packed_pair_offsets[8]={0,16,32,48,128,144,160,176};
  size_t pair_vl=__riscv_vsetvl_e64m1(8);
  vuint64m1_t packed_pair_index=__riscv_vle64_v_u64m1(packed_pair_offsets,pair_vl);
  for (uint32_t b=0;b<64;b+=8) {
    vint64m1_t u0=__riscv_vluxei64_v_i64m1((const int64_t *)(element+4*b+0),packed_pair_index,pair_vl);
    vint64m1_t v0=__riscv_vluxei64_v_i64m1((const int64_t *)(element+4*b+8),packed_pair_index,pair_vl);
    vint64m1_t u1=__riscv_vluxei64_v_i64m1((const int64_t *)(element+4*b+1),packed_pair_index,pair_vl);
    vint64m1_t v1=__riscv_vluxei64_v_i64m1((const int64_t *)(element+4*b+9),packed_pair_index,pair_vl);
#else
  size_t pair_vl=__riscv_vsetvl_e64m1(4);
  for (uint32_t b=0;b<64;b+=4) {
    vint64m1_t u0=__riscv_vlse64_v_i64m1((const int64_t *)(element+4*b+0),16,pair_vl);
    vint64m1_t v0=__riscv_vlse64_v_i64m1((const int64_t *)(element+4*b+8),16,pair_vl);
    vint64m1_t u1=__riscv_vlse64_v_i64m1((const int64_t *)(element+4*b+1),16,pair_vl);
    vint64m1_t v1=__riscv_vlse64_v_i64m1((const int64_t *)(element+4*b+9),16,pair_vl);
#endif
    vint64m1_t wa=__riscv_vlse64_v_i64m1((const int64_t *)(rootOfUnityInverseTable+128+2*b),16,pair_vl);
    vint64m1_t pa=__riscv_vlse64_v_i64m1((const int64_t *)(preconRootOfUnityInverseTable+128+2*b),16,pair_vl);
    vint64m1_t wb=__riscv_vlse64_v_i64m1((const int64_t *)(rootOfUnityInverseTable+128+2*b+1),16,pair_vl);
    vint64m1_t pb=__riscv_vlse64_v_i64m1((const int64_t *)(preconRootOfUnityInverseTable+128+2*b+1),16,pair_vl);
    vint64m1_t wc=__riscv_vle64_v_i64m1((const int64_t *)(rootOfUnityInverseTable+64+b),pair_vl);
    vint64m1_t pc=__riscv_vle64_v_i64m1((const int64_t *)(preconRootOfUnityInverseTable+64+b),pair_vl);
    vint64m1_t s0=cham_inverse_pair_product(__riscv_vadd_vv_i64m1(u0,v0,pair_vl),v_cycloOrderInv,v_preconCycloOrderInv,v_coef_mod,pair_vl);
    vint64m1_t d0=cham_inverse_pair_product(__riscv_vadd_vv_i64m1(__riscv_vsub_vv_i64m1(u0,v0,pair_vl),v_coef_mod_2q,pair_vl),wa,pa,v_coef_mod,pair_vl);
    vint64m1_t s1=cham_inverse_pair_product(__riscv_vadd_vv_i64m1(u1,v1,pair_vl),v_cycloOrderInv,v_preconCycloOrderInv,v_coef_mod,pair_vl);
    vint64m1_t d1=cham_inverse_pair_product(__riscv_vadd_vv_i64m1(__riscv_vsub_vv_i64m1(u1,v1,pair_vl),v_coef_mod_2q,pair_vl),wb,pb,v_coef_mod,pair_vl);
    __riscv_vse64_v_i64m1((int64_t *)(auxiliary_array+b+0),ara_ntt_forward_c1(__riscv_vadd_vv_i64m1(s0,s1,pair_vl),v_coef_mod_2q,pair_vl),pair_vl);
    __riscv_vse64_v_i64m1((int64_t *)(auxiliary_array+b+64),ara_ntt_forward_c1(__riscv_vadd_vv_i64m1(d0,d1,pair_vl),v_coef_mod_2q,pair_vl),pair_vl);
    __riscv_vse64_v_i64m1((int64_t *)(auxiliary_array+b+128),cham_inverse_pair_product(__riscv_vadd_vv_i64m1(__riscv_vsub_vv_i64m1(s0,s1,pair_vl),v_coef_mod_2q,pair_vl),wc,pc,v_coef_mod,pair_vl),pair_vl);
    __riscv_vse64_v_i64m1((int64_t *)(auxiliary_array+b+192),cham_inverse_pair_product(__riscv_vadd_vv_i64m1(__riscv_vsub_vv_i64m1(d0,d1,pair_vl),v_coef_mod_2q,pair_vl),wc,pc,v_coef_mod,pair_vl),pair_vl);
  }
  input_stage_array=auxiliary_array;
  output_stage_array=element;
  m=32;
  element_or_aux=1;
#ifdef CHAM_INVERSE_STAGE23_FUSED
  pair_vl=__riscv_vsetvl_e64m1(8);
  for (uint32_t b=0;b<64;b+=8) {
    vint64m1_t u0=__riscv_vlse64_v_i64m1((const int64_t *)(input_stage_array+4*b+0),32,pair_vl);
    vint64m1_t v0=__riscv_vlse64_v_i64m1((const int64_t *)(input_stage_array+4*b+1),32,pair_vl);
    vint64m1_t u1=__riscv_vlse64_v_i64m1((const int64_t *)(input_stage_array+4*b+2),32,pair_vl);
    vint64m1_t v1=__riscv_vlse64_v_i64m1((const int64_t *)(input_stage_array+4*b+3),32,pair_vl);
    vint64m1_t wa=__riscv_vlse64_v_i64m1((const int64_t *)(rootOfUnityInverseTable+32+((2*b)&31)),16,pair_vl);
    vint64m1_t pa=__riscv_vlse64_v_i64m1((const int64_t *)(preconRootOfUnityInverseTable+32+((2*b)&31)),16,pair_vl);
    vint64m1_t wb=__riscv_vlse64_v_i64m1((const int64_t *)(rootOfUnityInverseTable+32+((2*b)&31)+1),16,pair_vl);
    vint64m1_t pb=__riscv_vlse64_v_i64m1((const int64_t *)(preconRootOfUnityInverseTable+32+((2*b)&31)+1),16,pair_vl);
    vint64m1_t wc=__riscv_vle64_v_i64m1((const int64_t *)(rootOfUnityInverseTable+16+(b&15)),pair_vl);
    vint64m1_t pc=__riscv_vle64_v_i64m1((const int64_t *)(preconRootOfUnityInverseTable+16+(b&15)),pair_vl);
    vint64m1_t s0=ara_ntt_forward_c1(__riscv_vadd_vv_i64m1(u0,v0,pair_vl),v_coef_mod_2q,pair_vl);
    vint64m1_t d0=cham_inverse_pair_product(__riscv_vadd_vv_i64m1(__riscv_vsub_vv_i64m1(u0,v0,pair_vl),v_coef_mod_2q,pair_vl),wa,pa,v_coef_mod,pair_vl);
    vint64m1_t s1=ara_ntt_forward_c1(__riscv_vadd_vv_i64m1(u1,v1,pair_vl),v_coef_mod_2q,pair_vl);
    vint64m1_t d1=cham_inverse_pair_product(__riscv_vadd_vv_i64m1(__riscv_vsub_vv_i64m1(u1,v1,pair_vl),v_coef_mod_2q,pair_vl),wb,pb,v_coef_mod,pair_vl);
    __riscv_vse64_v_i64m1((int64_t *)(output_stage_array+b+0),ara_ntt_forward_c1(__riscv_vadd_vv_i64m1(s0,s1,pair_vl),v_coef_mod_2q,pair_vl),pair_vl);
    __riscv_vse64_v_i64m1((int64_t *)(output_stage_array+b+64),ara_ntt_forward_c1(__riscv_vadd_vv_i64m1(d0,d1,pair_vl),v_coef_mod_2q,pair_vl),pair_vl);
    __riscv_vse64_v_i64m1((int64_t *)(output_stage_array+b+128),cham_inverse_pair_product(__riscv_vadd_vv_i64m1(__riscv_vsub_vv_i64m1(s0,s1,pair_vl),v_coef_mod_2q,pair_vl),wc,pc,v_coef_mod,pair_vl),pair_vl);
    __riscv_vse64_v_i64m1((int64_t *)(output_stage_array+b+192),cham_inverse_pair_product(__riscv_vadd_vv_i64m1(__riscv_vsub_vv_i64m1(d0,d1,pair_vl),v_coef_mod_2q,pair_vl),wc,pc,v_coef_mod,pair_vl),pair_vl);
  }
  input_stage_array=element;
  output_stage_array=auxiliary_array;
  m=8;
  element_or_aux=0;
#endif
  vl=__riscv_vsetvl_e64m1(p);
#else
  for (uint32_t i = 0; i < (m >> log_of_vl); i++) {
    uint64_t index = (uint64_t)i << log_of_vl;

    vint64m1_t v_S = __riscv_vle64_v_i64m1(
        (const int64_t *)&rootOfUnityInverseTable[index + m], vl);
    vint64m1_t v_precomp_aux = __riscv_vle64_v_i64m1(
        (const int64_t *)&preconRootOfUnityInverseTable[index + m], vl);

#ifdef CHAM_M1_PACKED_TILES
    vint64m1_t v_U, v_V;
    if (cham_ntt_m1.inverse_packed) {
      v_U=__riscv_vle64_v_i64m1((const int64_t *)&input_stage_array[index<<1],vl);
      v_V=__riscv_vle64_v_i64m1((const int64_t *)&input_stage_array[(index<<1)+vl],vl);
    } else {
      v_U=__riscv_vlse64_v_i64m1((const int64_t *)&input_stage_array[index<<1],16,vl);
      v_V=__riscv_vlse64_v_i64m1((const int64_t *)&input_stage_array[(index<<1)+1],16,vl);
    }
#else
    vint64m1_t v_U = __riscv_vlse64_v_i64m1(
        (const int64_t *)&(input_stage_array[(index << 1)]), 16, vl);
    vint64m1_t v_V = __riscv_vlse64_v_i64m1(
        (const int64_t *)&(input_stage_array[(index << 1) + 1]), 16, vl);
#endif

#ifdef CHAM_INVERSE_FIRST_ILP
#if !defined(CHAM_INVERSE_LAZY) || !defined(CHAM_INVERSE_NORM) || !defined(NTT_INVERSE_BRANCHLESS)
#error "CHAM_INVERSE_FIRST_ILP requires lazy normalized branchless inverse"
#endif
    vint64m1_t v_result_0 = __riscv_vadd_vv_i64m1(v_U, v_V, vl);
    vint64m1_t v_result_1 = __riscv_vsub_vv_i64m1(v_U, v_V, vl);
    v_result_1 = ara_ntt_inverse_difference(v_result_1, ARA_NTT_INVERSE_RANGE_MOD(v_coef_mod), vl);
    vint64m1_t v_q0 = __riscv_vmulh_vv_i64m1(v_result_0, v_preconCycloOrderInv, vl);
    vint64m1_t v_q1 = __riscv_vmulh_vv_i64m1(v_result_1, v_precomp_aux, vl);
    vint64m1_t v_mult0 = __riscv_vmul_vv_i64m1(v_result_0, v_cycloOrderInv, vl);
    vint64m1_t v_mult1 = __riscv_vmul_vv_i64m1(v_result_1, v_S, vl);
    vint64m1_t v_aux0 = ARA_NTT_INVERSE_MULTIPLE(v_q0, v_coef_mod, vl);
    vint64m1_t v_aux1 = ARA_NTT_INVERSE_MULTIPLE(v_q1, v_coef_mod, vl);
    v_result_0 = ARA_NTT_INVERSE_RESIDUAL(v_mult0, v_aux0, v_coef_mod, vl);
    v_result_1 = ARA_NTT_INVERSE_RESIDUAL(v_mult1, v_aux1, v_coef_mod, vl);
    v_result_0 = ARA_NTT_INVERSE_PRODUCT_C1(v_result_0, v_coef_mod, vl);
    v_result_1 = ARA_NTT_INVERSE_PRODUCT_C1(v_result_1, v_coef_mod, vl);
#else
    vint64m1_t v_result_0 = __riscv_vadd_vv_i64m1(v_U, v_V, vl);
#ifdef NTT_INVERSE_BRANCHLESS
#ifndef CHAM_INVERSE_LAZY
    v_result_0 = ARA_NTT_INVERSE_PRODUCT_C1(v_result_0, v_coef_mod, vl);
#endif
#else
    vbool64_t mask = __riscv_vmsleu_vv_u64m1_b64(
        __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
        __riscv_vreinterpret_v_i64m1_u64m1(v_result_0), vl);
    v_result_0 =
        __riscv_vsub_vv_i64m1_mu(mask, v_result_0, v_result_0, v_coef_mod, vl);
#endif

    // The Shoup quotient must be estimated from the value being multiplied:
    // v_result_0 = (v_U + v_V) mod q, matching intt_scalar_gs_ref/ntt.cpp.
    vint64m1_t v_q =
        __riscv_vmulh_vv_i64m1(v_result_0, v_preconCycloOrderInv, vl);
    vint64m1_t v_mult =
        __riscv_vmul_vv_i64m1(v_result_0, v_cycloOrderInv, vl);
    vint64m1_t v_aux = ARA_NTT_INVERSE_MULTIPLE(v_q, v_coef_mod, vl);
    v_result_0 = ARA_NTT_INVERSE_RESIDUAL(v_mult, v_aux, v_coef_mod, vl);
#ifdef NTT_INVERSE_BRANCHLESS
    v_result_0 = ARA_NTT_INVERSE_PRODUCT_C1(v_result_0, v_coef_mod, vl);
#else
    mask = __riscv_vmsleu_vv_u64m1_b64(
        __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
        __riscv_vreinterpret_v_i64m1_u64m1(v_result_0), vl);
    v_result_0 =
        __riscv_vsub_vv_i64m1_mu(mask, v_result_0, v_result_0, v_coef_mod, vl);
#endif

    vint64m1_t v_result_1 = __riscv_vsub_vv_i64m1(v_U, v_V, vl);
#ifdef NTT_INVERSE_BRANCHLESS
    v_result_1 = ara_ntt_inverse_difference(v_result_1, ARA_NTT_INVERSE_RANGE_MOD(v_coef_mod), vl);
#else
    mask = __riscv_vmsleu_vv_u64m1_b64(
        __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
        __riscv_vreinterpret_v_i64m1_u64m1(v_result_1), vl);
    v_result_1 =
        __riscv_vadd_vv_i64m1_mu(mask, v_result_1, v_result_1, v_coef_mod, vl);
#endif

    v_q = __riscv_vmulh_vv_i64m1(v_result_1, v_precomp_aux, vl);
    v_mult = __riscv_vmul_vv_i64m1(v_result_1, v_S, vl);
    v_aux = ARA_NTT_INVERSE_MULTIPLE(v_q, v_coef_mod, vl);
    v_result_1 = ARA_NTT_INVERSE_RESIDUAL(v_mult, v_aux, v_coef_mod, vl);
#ifdef NTT_INVERSE_BRANCHLESS
    v_result_1 = ARA_NTT_INVERSE_PRODUCT_C1(v_result_1, v_coef_mod, vl);
#else
    mask = __riscv_vmsleu_vv_u64m1_b64(
        __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
        __riscv_vreinterpret_v_i64m1_u64m1(v_result_1), vl);
    v_result_1 =
        __riscv_vsub_vv_i64m1_mu(mask, v_result_1, v_result_1, v_coef_mod, vl);
#endif

#ifndef CHAM_INVERSE_NORM
    /* Prepared first-stage twiddles already include N^-1 when enabled. */
    v_q = __riscv_vmulh_vv_i64m1(v_result_1, v_preconCycloOrderInv, vl);
    v_mult = __riscv_vmul_vv_i64m1(v_result_1, v_cycloOrderInv, vl);
    v_aux = ARA_NTT_INVERSE_MULTIPLE(v_q, v_coef_mod, vl);
    v_result_1 = ARA_NTT_INVERSE_RESIDUAL(v_mult, v_aux, v_coef_mod, vl);
#ifdef NTT_INVERSE_BRANCHLESS
    v_result_1 = ARA_NTT_INVERSE_PRODUCT_C1(v_result_1, v_coef_mod, vl);
#else
    mask = __riscv_vmsleu_vv_u64m1_b64(
        __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
        __riscv_vreinterpret_v_i64m1_u64m1(v_result_1), vl);
    v_result_1 =
        __riscv_vsub_vv_i64m1_mu(mask, v_result_1, v_result_1, v_coef_mod, vl);
#endif

#endif

#endif

    __riscv_vse64_v_i64m1((int64_t *)&(output_stage_array[index]),
                          v_result_0, vl);
    __riscv_vse64_v_i64m1(
        (int64_t *)&(output_stage_array[index + stopvalue_sft1]), v_result_1,
        vl);
  }

  swap_pointer_aux = output_stage_array;
  output_stage_array = input_stage_array;
  input_stage_array = swap_pointer_aux;
  m >>= 1;
  element_or_aux ^= 1;

#endif

#ifdef CHAM_INVERSE_REMAINING_PAIRS_FUSED
  if (p!=256 || vl!=8 || m!=8 || element_or_aux!=0 || input_stage_array!=element) __builtin_trap();
  static const uint64_t even_index[8]={0,2,4,6,0,2,4,6};
  static const uint64_t odd_index[8]={1,3,5,7,1,3,5,7};
  vuint64m1_t ie=__riscv_vle64_v_u64m1(even_index,vl);
  vuint64m1_t io=__riscv_vle64_v_u64m1(odd_index,vl);
  vint64m1_t roots=__riscv_vle64_v_i64m1((const int64_t *)(rootOfUnityInverseTable+8),vl);
  vint64m1_t precon=__riscv_vle64_v_i64m1((const int64_t *)(preconRootOfUnityInverseTable+8),vl);
  cham_inverse_lazy_pair(element,auxiliary_array,v_coef_mod,v_coef_mod_2q,
    __riscv_vrgather_vv_i64m1(roots,ie,vl),__riscv_vrgather_vv_i64m1(precon,ie,vl),
    __riscv_vrgather_vv_i64m1(roots,io,vl),__riscv_vrgather_vv_i64m1(precon,io,vl),
    __riscv_vle64_v_i64m1((const int64_t *)cham_inverse_early_roots,vl),
    __riscv_vle64_v_i64m1((const int64_t *)cham_inverse_early_precon,vl),vl,0);
  cham_inverse_lazy_pair(auxiliary_array,element,v_coef_mod,v_coef_mod_2q,
    __riscv_vmv_v_x_i64m1(rootOfUnityInverseTable[2],vl),__riscv_vmv_v_x_i64m1(preconRootOfUnityInverseTable[2],vl),
    __riscv_vmv_v_x_i64m1(rootOfUnityInverseTable[3],vl),__riscv_vmv_v_x_i64m1(preconRootOfUnityInverseTable[3],vl),
    __riscv_vmv_v_x_i64m1(rootOfUnityInverseTable[1],vl),__riscv_vmv_v_x_i64m1(preconRootOfUnityInverseTable[1],vl),vl,1);
  return;
#endif

  for (; m >= (uint32_t)vl; m >>= 1, element_or_aux ^= 1) {
    for (uint32_t i = 0; i < (m >> log_of_vl); i++) {
      uint64_t index = (uint64_t)i << log_of_vl;

      vint64m1_t v_S = __riscv_vle64_v_i64m1(
          (const int64_t *)&rootOfUnityInverseTable[index + m], vl);
      vint64m1_t v_precomp_aux = __riscv_vle64_v_i64m1(
          (const int64_t *)&preconRootOfUnityInverseTable[index + m], vl);

      for (uint32_t j = 0; j < (stopvalue_sft1 / m); j += 2) {
        vint64m1_t v_U = __riscv_vlse64_v_i64m1(
            (const int64_t *)&(input_stage_array[((index + j * m) << 1)]),
            16, vl);
        vint64m1_t v_V = __riscv_vlse64_v_i64m1(
            (const int64_t *)&(input_stage_array[((index + j * m) << 1) + 1]),
            16, vl);
        vint64m1_t _v_U = __riscv_vlse64_v_i64m1(
            (const int64_t
                 *)&(input_stage_array[((index + (j + 1) * m) << 1)]),
            16, vl);
        vint64m1_t _v_V = __riscv_vlse64_v_i64m1(
            (const int64_t
                 *)&(input_stage_array[((index + (j + 1) * m) << 1) + 1]),
            16, vl);

        vint64m1_t v_result_0 = __riscv_vadd_vv_i64m1(v_U, v_V, vl);
        vint64m1_t _v_result_0 = __riscv_vadd_vv_i64m1(_v_U, _v_V, vl);

#ifdef NTT_INVERSE_BRANCHLESS
        v_result_0 = ARA_NTT_INVERSE_SUM_C1(v_result_0, v_coef_mod, vl);
#else
        vbool64_t mask = __riscv_vmsleu_vv_u64m1_b64(
            __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
            __riscv_vreinterpret_v_i64m1_u64m1(v_result_0), vl);
        v_result_0 = __riscv_vsub_vv_i64m1_mu(mask, v_result_0, v_result_0,
                                              v_coef_mod, vl);
#endif
#ifdef NTT_INVERSE_BRANCHLESS
        _v_result_0 = ARA_NTT_INVERSE_SUM_C1(_v_result_0, v_coef_mod, vl);
#else
        vbool64_t _mask = __riscv_vmsleu_vv_u64m1_b64(
            __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
            __riscv_vreinterpret_v_i64m1_u64m1(_v_result_0), vl);
        _v_result_0 = __riscv_vsub_vv_i64m1_mu(
            _mask, _v_result_0, _v_result_0, v_coef_mod, vl);
#endif

        vint64m1_t v_result_1 = __riscv_vsub_vv_i64m1(v_U, v_V, vl);
#ifdef NTT_INVERSE_BRANCHLESS
        v_result_1 = ara_ntt_inverse_difference(v_result_1, ARA_NTT_INVERSE_RANGE_MOD(v_coef_mod), vl);
#else
        mask = __riscv_vmsleu_vv_u64m1_b64(
            __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
            __riscv_vreinterpret_v_i64m1_u64m1(v_result_1), vl);
        v_result_1 = __riscv_vadd_vv_i64m1_mu(mask, v_result_1, v_result_1,
                                              v_coef_mod, vl);
#endif
        vint64m1_t _v_result_1 = __riscv_vsub_vv_i64m1(_v_U, _v_V, vl);
#ifdef NTT_INVERSE_BRANCHLESS
        _v_result_1 = ara_ntt_inverse_difference(_v_result_1, ARA_NTT_INVERSE_RANGE_MOD(v_coef_mod), vl);
#else
        _mask = __riscv_vmsleu_vv_u64m1_b64(
            __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
            __riscv_vreinterpret_v_i64m1_u64m1(_v_result_1), vl);
        _v_result_1 = __riscv_vadd_vv_i64m1_mu(
            _mask, _v_result_1, _v_result_1, v_coef_mod, vl);
#endif

        vint64m1_t v_q =
            __riscv_vmulh_vv_i64m1(v_result_1, v_precomp_aux, vl);
        vint64m1_t _v_q =
            __riscv_vmulh_vv_i64m1(_v_result_1, v_precomp_aux, vl);

#ifdef CHAM_INVERSE_PAIR_ILP
        vint64m1_t _v_mult = __riscv_vmul_vv_i64m1(_v_result_1, v_S, vl);
#endif
        vint64m1_t v_mult = __riscv_vmul_vv_i64m1(v_result_1, v_S, vl);
        vint64m1_t v_aux = ARA_NTT_INVERSE_MULTIPLE(v_q, v_coef_mod, vl);
        v_result_1 = ARA_NTT_INVERSE_RESIDUAL(v_mult, v_aux, v_coef_mod, vl);
#ifdef NTT_INVERSE_BRANCHLESS
        v_result_1 = ARA_NTT_INVERSE_PRODUCT_C1(v_result_1, v_coef_mod, vl);
#else
        mask = __riscv_vmsleu_vv_u64m1_b64(
            __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
            __riscv_vreinterpret_v_i64m1_u64m1(v_result_1), vl);
        v_result_1 = __riscv_vsub_vv_i64m1_mu(mask, v_result_1, v_result_1,
                                              v_coef_mod, vl);
#endif

#ifndef CHAM_INVERSE_PAIR_ILP
        vint64m1_t _v_mult = __riscv_vmul_vv_i64m1(_v_result_1, v_S, vl);
#endif
        vint64m1_t _v_aux = ARA_NTT_INVERSE_MULTIPLE(_v_q, v_coef_mod, vl);
        _v_result_1 = ARA_NTT_INVERSE_RESIDUAL(_v_mult, _v_aux, v_coef_mod, vl);
#ifdef NTT_INVERSE_BRANCHLESS
        _v_result_1 = ARA_NTT_INVERSE_PRODUCT_C1(_v_result_1, v_coef_mod, vl);
#else
        _mask = __riscv_vmsleu_vv_u64m1_b64(
            __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
            __riscv_vreinterpret_v_i64m1_u64m1(_v_result_1), vl);
        _v_result_1 = __riscv_vsub_vv_i64m1_mu(
            _mask, _v_result_1, _v_result_1, v_coef_mod, vl);
#endif

        __riscv_vse64_v_i64m1(
            (int64_t *)&(output_stage_array[index + j * m]), v_result_0, vl);
        __riscv_vse64_v_i64m1(
            (int64_t *)&(output_stage_array[index + j * m + stopvalue_sft1]),
            v_result_1, vl);
        __riscv_vse64_v_i64m1(
            (int64_t *)&(output_stage_array[index + (j + 1) * m]),
            _v_result_0, vl);
        __riscv_vse64_v_i64m1(
            (int64_t *)&(output_stage_array[index + (j + 1) * m +
                                             stopvalue_sft1]),
            _v_result_1, vl);
      }
    }

    swap_pointer_aux = output_stage_array;
    output_stage_array = input_stage_array;
    input_stage_array = swap_pointer_aux;
  }

  vint64m1_t v_omega_og = __riscv_vle64_v_i64m1(
      (const int64_t *)&rootOfUnityInverseTable[0], vl);
  vint64m1_t v_precomp_og = __riscv_vle64_v_i64m1(
      (const int64_t *)&preconRootOfUnityInverseTable[0], vl);

  for (; m >= 2; m >>= 1, element_or_aux ^= 1) {
#ifdef CHAM_INVERSE_PREPARED_TWIDDLES
    if (vl != 8 || m > 4) __builtin_trap();
    size_t early_offset = (m == 4 ? 0 : 8);
    vint64m1_t v_S = __riscv_vle64_v_i64m1((const int64_t *)(cham_inverse_early_roots + early_offset), vl);
    vint64m1_t v_precomp_aux = __riscv_vle64_v_i64m1((const int64_t *)(cham_inverse_early_precon + early_offset), vl);
#else
    vuint64m1_t v_index =
        __riscv_vand_vv_u64m1(v_index_original, v_index_stage_aux, vl);
    v_index = __riscv_vadd_vv_u64m1(v_index, v_m, vl);

    vint64m1_t v_S = __riscv_vreinterpret_v_u64m1_i64m1(
        __riscv_vrgather_vv_u64m1(
            __riscv_vreinterpret_v_i64m1_u64m1(v_omega_og), v_index, vl));
    vint64m1_t v_precomp_aux =
        __riscv_vreinterpret_v_u64m1_i64m1(__riscv_vrgather_vv_u64m1(
            __riscv_vreinterpret_v_i64m1_u64m1(v_precomp_og), v_index, vl));

    v_index_stage_aux =
        __riscv_vsrl_vv_u64m1(v_index_stage_aux, v_index_1, vl);
    v_m = __riscv_vsrl_vv_u64m1(v_m, v_index_1, vl);

#endif

    for (uint32_t i = 0; i < p; i += (uint32_t)(vl << 2)) {
      uint32_t ii = i + (uint32_t)(vl << 1);

      vint64m1_t v_U = __riscv_vlse64_v_i64m1(
          (const int64_t *)&(input_stage_array[i]), 16, vl);
      vint64m1_t v_V = __riscv_vlse64_v_i64m1(
          (const int64_t *)&(input_stage_array[i + 1]), 16, vl);
      vint64m1_t _v_U = __riscv_vlse64_v_i64m1(
          (const int64_t *)&(input_stage_array[ii]), 16, vl);
      vint64m1_t _v_V = __riscv_vlse64_v_i64m1(
          (const int64_t *)&(input_stage_array[ii + 1]), 16, vl);

      vint64m1_t v_result_0 = __riscv_vadd_vv_i64m1(v_U, v_V, vl);
      vint64m1_t _v_result_0 = __riscv_vadd_vv_i64m1(_v_U, _v_V, vl);

#ifdef NTT_INVERSE_BRANCHLESS
      v_result_0 = ARA_NTT_INVERSE_SUM_C1(v_result_0, v_coef_mod, vl);
#else
      vbool64_t mask = __riscv_vmsleu_vv_u64m1_b64(
          __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
          __riscv_vreinterpret_v_i64m1_u64m1(v_result_0), vl);
      v_result_0 = __riscv_vsub_vv_i64m1_mu(mask, v_result_0, v_result_0,
                                            v_coef_mod, vl);
#endif
#ifdef NTT_INVERSE_BRANCHLESS
      _v_result_0 = ARA_NTT_INVERSE_SUM_C1(_v_result_0, v_coef_mod, vl);
#else
      vbool64_t _mask = __riscv_vmsleu_vv_u64m1_b64(
          __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
          __riscv_vreinterpret_v_i64m1_u64m1(_v_result_0), vl);
      _v_result_0 = __riscv_vsub_vv_i64m1_mu(_mask, _v_result_0,
                                             _v_result_0, v_coef_mod, vl);
#endif

      vint64m1_t v_result_1 = __riscv_vsub_vv_i64m1(v_U, v_V, vl);
#ifdef NTT_INVERSE_BRANCHLESS
      v_result_1 = ara_ntt_inverse_difference(v_result_1, ARA_NTT_INVERSE_RANGE_MOD(v_coef_mod), vl);
#else
      mask = __riscv_vmsleu_vv_u64m1_b64(
          __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
          __riscv_vreinterpret_v_i64m1_u64m1(v_result_1), vl);
      v_result_1 = __riscv_vadd_vv_i64m1_mu(mask, v_result_1, v_result_1,
                                            v_coef_mod, vl);
#endif
      vint64m1_t _v_result_1 = __riscv_vsub_vv_i64m1(_v_U, _v_V, vl);
#ifdef NTT_INVERSE_BRANCHLESS
      _v_result_1 = ara_ntt_inverse_difference(_v_result_1, ARA_NTT_INVERSE_RANGE_MOD(v_coef_mod), vl);
#else
      _mask = __riscv_vmsleu_vv_u64m1_b64(
          __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
          __riscv_vreinterpret_v_i64m1_u64m1(_v_result_1), vl);
      _v_result_1 = __riscv_vadd_vv_i64m1_mu(_mask, _v_result_1,
                                             _v_result_1, v_coef_mod, vl);
#endif

      vint64m1_t v_q =
          __riscv_vmulh_vv_i64m1(v_result_1, v_precomp_aux, vl);
      vint64m1_t _v_q =
          __riscv_vmulh_vv_i64m1(_v_result_1, v_precomp_aux, vl);

#ifdef CHAM_INVERSE_PAIR_ILP
      vint64m1_t _v_mult = __riscv_vmul_vv_i64m1(_v_result_1, v_S, vl);
#endif
      vint64m1_t v_mult = __riscv_vmul_vv_i64m1(v_result_1, v_S, vl);
      vint64m1_t v_aux = ARA_NTT_INVERSE_MULTIPLE(v_q, v_coef_mod, vl);
      v_result_1 = ARA_NTT_INVERSE_RESIDUAL(v_mult, v_aux, v_coef_mod, vl);
#ifdef NTT_INVERSE_BRANCHLESS
      v_result_1 = ARA_NTT_INVERSE_PRODUCT_C1(v_result_1, v_coef_mod, vl);
#else
      mask = __riscv_vmsleu_vv_u64m1_b64(
          __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
          __riscv_vreinterpret_v_i64m1_u64m1(v_result_1), vl);
      v_result_1 = __riscv_vsub_vv_i64m1_mu(mask, v_result_1, v_result_1,
                                            v_coef_mod, vl);
#endif

#ifndef CHAM_INVERSE_PAIR_ILP
      vint64m1_t _v_mult = __riscv_vmul_vv_i64m1(_v_result_1, v_S, vl);
#endif
      vint64m1_t _v_aux = ARA_NTT_INVERSE_MULTIPLE(_v_q, v_coef_mod, vl);
      _v_result_1 = ARA_NTT_INVERSE_RESIDUAL(_v_mult, _v_aux, v_coef_mod, vl);
#ifdef NTT_INVERSE_BRANCHLESS
      _v_result_1 = ARA_NTT_INVERSE_PRODUCT_C1(_v_result_1, v_coef_mod, vl);
#else
      _mask = __riscv_vmsleu_vv_u64m1_b64(
          __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
          __riscv_vreinterpret_v_i64m1_u64m1(_v_result_1), vl);
      _v_result_1 = __riscv_vsub_vv_i64m1_mu(_mask, _v_result_1,
                                             _v_result_1, v_coef_mod, vl);
#endif

      __riscv_vse64_v_i64m1((int64_t *)&(output_stage_array[i >> 1]),
                            v_result_0, vl);
      __riscv_vse64_v_i64m1(
          (int64_t *)&(output_stage_array[(i >> 1) + stopvalue_sft1]),
          v_result_1, vl);
      __riscv_vse64_v_i64m1((int64_t *)&(output_stage_array[ii >> 1]),
                            _v_result_0, vl);
      __riscv_vse64_v_i64m1(
          (int64_t *)&(output_stage_array[(ii >> 1) + stopvalue_sft1]),
          _v_result_1, vl);
    }

    swap_pointer_aux = output_stage_array;
    output_stage_array = input_stage_array;
    input_stage_array = swap_pointer_aux;
  }

  if (m != 0) {
    v_omega_og = __riscv_vmv_v_x_i64m1(
        (int64_t)rootOfUnityInverseTable[1], vl);
    v_precomp_og = __riscv_vmv_v_x_i64m1(
        (int64_t)preconRootOfUnityInverseTable[1], vl);

    for (uint32_t i = 0; i < p; i += (uint32_t)(vl << 2)) {
      uint32_t ii = i + (uint32_t)(vl << 1);

      vint64m1_t v_U = __riscv_vlse64_v_i64m1(
          (const int64_t *)&(input_stage_array[i]), 16, vl);
      vint64m1_t v_V = __riscv_vlse64_v_i64m1(
          (const int64_t *)&(input_stage_array[i + 1]), 16, vl);
      vint64m1_t _v_U = __riscv_vlse64_v_i64m1(
          (const int64_t *)&(input_stage_array[ii]), 16, vl);
      vint64m1_t _v_V = __riscv_vlse64_v_i64m1(
          (const int64_t *)&(input_stage_array[ii + 1]), 16, vl);

      vint64m1_t v_result_0 = __riscv_vadd_vv_i64m1(v_U, v_V, vl);
      vint64m1_t _v_result_0 = __riscv_vadd_vv_i64m1(_v_U, _v_V, vl);

#ifdef NTT_INVERSE_BRANCHLESS
      v_result_0 = ARA_NTT_INVERSE_SUM_C1(v_result_0, v_coef_mod, vl);
#else
      vbool64_t mask = __riscv_vmsleu_vv_u64m1_b64(
          __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
          __riscv_vreinterpret_v_i64m1_u64m1(v_result_0), vl);
      v_result_0 = __riscv_vsub_vv_i64m1_mu(mask, v_result_0, v_result_0,
                                            v_coef_mod, vl);
#endif
#ifdef NTT_INVERSE_BRANCHLESS
      _v_result_0 = ARA_NTT_INVERSE_SUM_C1(_v_result_0, v_coef_mod, vl);
#else
      vbool64_t _mask = __riscv_vmsleu_vv_u64m1_b64(
          __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
          __riscv_vreinterpret_v_i64m1_u64m1(_v_result_0), vl);
      _v_result_0 = __riscv_vsub_vv_i64m1_mu(_mask, _v_result_0,
                                             _v_result_0, v_coef_mod, vl);
#endif

      vint64m1_t v_result_1 = __riscv_vsub_vv_i64m1(v_U, v_V, vl);
#ifdef NTT_INVERSE_BRANCHLESS
      v_result_1 = ara_ntt_inverse_difference(v_result_1, ARA_NTT_INVERSE_RANGE_MOD(v_coef_mod), vl);
#else
      mask = __riscv_vmsleu_vv_u64m1_b64(
          __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
          __riscv_vreinterpret_v_i64m1_u64m1(v_result_1), vl);
      v_result_1 = __riscv_vadd_vv_i64m1_mu(mask, v_result_1, v_result_1,
                                            v_coef_mod, vl);
#endif
      vint64m1_t _v_result_1 = __riscv_vsub_vv_i64m1(_v_U, _v_V, vl);
#ifdef NTT_INVERSE_BRANCHLESS
      _v_result_1 = ara_ntt_inverse_difference(_v_result_1, ARA_NTT_INVERSE_RANGE_MOD(v_coef_mod), vl);
#else
      _mask = __riscv_vmsleu_vv_u64m1_b64(
          __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
          __riscv_vreinterpret_v_i64m1_u64m1(_v_result_1), vl);
      _v_result_1 = __riscv_vadd_vv_i64m1_mu(_mask, _v_result_1,
                                             _v_result_1, v_coef_mod, vl);
#endif

      vint64m1_t v_q =
          __riscv_vmulh_vv_i64m1(v_result_1, v_precomp_og, vl);
      vint64m1_t _v_q =
          __riscv_vmulh_vv_i64m1(_v_result_1, v_precomp_og, vl);

#ifdef CHAM_INVERSE_PAIR_ILP
      vint64m1_t _v_mult = __riscv_vmul_vv_i64m1(_v_result_1, v_omega_og, vl);
#endif
      vint64m1_t v_mult = __riscv_vmul_vv_i64m1(v_result_1, v_omega_og, vl);
      vint64m1_t v_aux = ARA_NTT_INVERSE_MULTIPLE(v_q, v_coef_mod, vl);
      v_result_1 = ARA_NTT_INVERSE_RESIDUAL(v_mult, v_aux, v_coef_mod, vl);
#ifdef NTT_INVERSE_BRANCHLESS
      v_result_1 = ARA_NTT_INVERSE_PRODUCT_C1(v_result_1, v_coef_mod, vl);
#else
      mask = __riscv_vmsleu_vv_u64m1_b64(
          __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
          __riscv_vreinterpret_v_i64m1_u64m1(v_result_1), vl);
      v_result_1 = __riscv_vsub_vv_i64m1_mu(mask, v_result_1, v_result_1,
                                            v_coef_mod, vl);
#endif

#ifndef CHAM_INVERSE_PAIR_ILP
      vint64m1_t _v_mult = __riscv_vmul_vv_i64m1(_v_result_1, v_omega_og, vl);
#endif
      vint64m1_t _v_aux = ARA_NTT_INVERSE_MULTIPLE(_v_q, v_coef_mod, vl);
      _v_result_1 = ARA_NTT_INVERSE_RESIDUAL(_v_mult, _v_aux, v_coef_mod, vl);
#ifdef NTT_INVERSE_BRANCHLESS
      _v_result_1 = ARA_NTT_INVERSE_PRODUCT_C1(_v_result_1, v_coef_mod, vl);
#else
      _mask = __riscv_vmsleu_vv_u64m1_b64(
          __riscv_vreinterpret_v_i64m1_u64m1(v_coef_mod),
          __riscv_vreinterpret_v_i64m1_u64m1(_v_result_1), vl);
      _v_result_1 = __riscv_vsub_vv_i64m1_mu(_mask, _v_result_1,
                                             _v_result_1, v_coef_mod, vl);
#endif

#if defined(CHAM_INVERSE_A2) && defined(CHAM_P2_LOCAL)
      const cham_ntt_a2_context a2_state=cham_ntt_a2;
#endif
      ARA_NTT_INVERSE_FINAL_STORE(i>>1,v_result_0);
      ARA_NTT_INVERSE_FINAL_STORE((i>>1)+stopvalue_sft1,v_result_1);
      ARA_NTT_INVERSE_FINAL_STORE(ii>>1,_v_result_0);
      ARA_NTT_INVERSE_FINAL_STORE((ii>>1)+stopvalue_sft1,_v_result_1);
    }

    element_or_aux ^= 1;
  }

  if (element_or_aux) {
    for (uint32_t i = 0; i < p; i += (uint32_t)vl) {
      vint64m1_t v_auxarr = __riscv_vle64_v_i64m1(
          (const int64_t *)&(output_stage_array[i]), vl);
      __riscv_vse64_v_i64m1((int64_t *)&element[i], v_auxarr, vl);
    }
  }
}
