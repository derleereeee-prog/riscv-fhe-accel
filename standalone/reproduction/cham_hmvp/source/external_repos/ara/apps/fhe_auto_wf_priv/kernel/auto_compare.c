#include <riscv_vector.h>
#include <stdint.h>
#include "auto_compare.h"

#define R 8U
#define C 512U
#ifndef AUTOMORPH_COLUMN_LIMIT
#define AUTOMORPH_COLUMN_LIMIT C
#endif
static uint64_t inverse_index[R][R], stride_offsets[R], carry[C], column[C];

static uint32_t modinv(uint32_t a, uint32_t m) {
  int64_t t=0, nt=1, r=m, nr=a;
  while (nr) { int64_t q=r/nr, st=t-q*nt, sr=r-q*nr; t=nt; nt=st; r=nr; nr=sr; }
  return (uint32_t)(t < 0 ? t + m : t);
}

uint32_t automorph_scalar_prepare_u(uint32_t n, uint32_t k) {
  return modinv(k, 2U * n);
}

void automorph_scalar_prepared(const uint64_t *src, uint64_t *dst,
                              uint32_t n, uint32_t u) {
  const uint32_t b=(u-1U)/2U;
  for (uint32_t x=0;x<n;++x) dst[((uint64_t)u*x+b)%n]=src[x];
}

void automorph_scalar(const uint64_t *src, uint64_t *dst, uint32_t n, uint32_t k) {
  automorph_scalar_prepared(src, dst, n, automorph_scalar_prepare_u(n, k));
}

void automorph_2d_prepare(uint32_t n, uint32_t k) {
  const uint32_t c=n/R, u=modinv(k,2U*n), b=(u-1U)/2U;
  for(uint32_t r=0;r<R;++r) stride_offsets[r]=(uint64_t)r*c*sizeof(uint64_t);
  for(uint32_t d=0;d<R;++d) for(uint32_t s=0;s<R;++s)
    inverse_index[d][((uint64_t)u*s+d)&(R-1U)]=s;
  for(uint32_t c0=0;c0<c;++c0) { uint64_t v=(uint64_t)u*c0+b; column[c0]=v%c; carry[c0]=(v/c)&(R-1U); }
}

void automorph_2d_indexed_rvv(const uint64_t *src, uint64_t *dst, uint32_t n) {
  const uint32_t c=n/R; const size_t vl=__riscv_vsetvl_e64m1(R);
  const vuint64m1_t strides=__riscv_vle64_v_u64m1(stride_offsets,vl);
  const uint32_t limit = AUTOMORPH_COLUMN_LIMIT < c ? AUTOMORPH_COLUMN_LIMIT : c;
  for(uint32_t c0=0;c0<limit;++c0) {
    const vuint64m1_t so=__riscv_vadd_vx_u64m1(strides,(uint64_t)c0*sizeof(uint64_t),vl);
    const vuint64m1_t source=__riscv_vloxei64_v_u64m1(src,so,vl);
    const vuint64m1_t idx=__riscv_vle64_v_u64m1(inverse_index[carry[c0]],vl);
    const vuint64m1_t data=__riscv_vrgather_vv_u64m1(source,idx,vl);
    const vuint64m1_t doff=__riscv_vadd_vx_u64m1(strides,column[c0]*sizeof(uint64_t),vl);
    __riscv_vsoxei64_v_u64m1(dst,doff,data,vl);
  }
  /* Ara may still have many indexed-store requests in flight when control
     returns to the scalar correctness loop. Establish scalar/vector memory
     completion before that loop reads dst. */
  __asm__ volatile("fence rw, rw" ::: "memory");
}

/* Two independent columns are staged before either result is stored.  The
 * mapping metadata is exactly the S1 metadata prepared above. */
void automorph_2d_indexed_s2_rvv(const uint64_t *src, uint64_t *dst, uint32_t n) {
  const uint32_t c = n / R;
  const size_t vl = __riscv_vsetvl_e64m1(R);
  const vuint64m1_t strides = __riscv_vle64_v_u64m1(stride_offsets, vl);
  for (uint32_t c0 = 0; c0 < c; c0 += 2) {
    const vuint64m1_t so0 = __riscv_vadd_vx_u64m1(strides, (uint64_t)c0 * sizeof(uint64_t), vl);
    const vuint64m1_t src0 = __riscv_vloxei64_v_u64m1(src, so0, vl);
    const vuint64m1_t idx0 = __riscv_vle64_v_u64m1(inverse_index[carry[c0]], vl);
    const vuint64m1_t data0 = __riscv_vrgather_vv_u64m1(src0, idx0, vl);

    const uint32_t c1 = c0 + 1;
    const vuint64m1_t so1 = __riscv_vadd_vx_u64m1(strides, (uint64_t)c1 * sizeof(uint64_t), vl);
    const vuint64m1_t src1 = __riscv_vloxei64_v_u64m1(src, so1, vl);
    const vuint64m1_t idx1 = __riscv_vle64_v_u64m1(inverse_index[carry[c1]], vl);
    const vuint64m1_t data1 = __riscv_vrgather_vv_u64m1(src1, idx1, vl);

    const vuint64m1_t doff0 = __riscv_vadd_vx_u64m1(strides, column[c0] * sizeof(uint64_t), vl);
    __riscv_vsoxei64_v_u64m1(dst, doff0, data0, vl);
    const vuint64m1_t doff1 = __riscv_vadd_vx_u64m1(strides, column[c1] * sizeof(uint64_t), vl);
    __riscv_vsoxei64_v_u64m1(dst, doff1, data1, vl);
  }
  __asm__ volatile("fence rw, rw" ::: "memory");
}

/* Four-column form.  S1's affine map and each column's eight-lane gather are
 * unchanged; only the lifetime of four independent columns is interleaved. */
void automorph_2d_indexed_s4_rvv(const uint64_t *src, uint64_t *dst, uint32_t n) {
  const uint32_t c = n / R;
  const size_t vl = __riscv_vsetvl_e64m1(R);
  const vuint64m1_t strides = __riscv_vle64_v_u64m1(stride_offsets, vl);
  for (uint32_t c0 = 0; c0 < c; c0 += 4) {
    const vuint64m1_t so0 = __riscv_vadd_vx_u64m1(strides, (uint64_t)c0 * sizeof(uint64_t), vl);
    const vuint64m1_t src0 = __riscv_vloxei64_v_u64m1(src, so0, vl);
    const vuint64m1_t idx0 = __riscv_vle64_v_u64m1(inverse_index[carry[c0]], vl);
    const vuint64m1_t data0 = __riscv_vrgather_vv_u64m1(src0, idx0, vl);

    const uint32_t c1 = c0 + 1;
    const vuint64m1_t so1 = __riscv_vadd_vx_u64m1(strides, (uint64_t)c1 * sizeof(uint64_t), vl);
    const vuint64m1_t src1 = __riscv_vloxei64_v_u64m1(src, so1, vl);
    const vuint64m1_t idx1 = __riscv_vle64_v_u64m1(inverse_index[carry[c1]], vl);
    const vuint64m1_t data1 = __riscv_vrgather_vv_u64m1(src1, idx1, vl);

    const uint32_t c2 = c0 + 2;
    const vuint64m1_t so2 = __riscv_vadd_vx_u64m1(strides, (uint64_t)c2 * sizeof(uint64_t), vl);
    const vuint64m1_t src2 = __riscv_vloxei64_v_u64m1(src, so2, vl);
    const vuint64m1_t idx2 = __riscv_vle64_v_u64m1(inverse_index[carry[c2]], vl);
    const vuint64m1_t data2 = __riscv_vrgather_vv_u64m1(src2, idx2, vl);

    const uint32_t c3 = c0 + 3;
    const vuint64m1_t so3 = __riscv_vadd_vx_u64m1(strides, (uint64_t)c3 * sizeof(uint64_t), vl);
    const vuint64m1_t src3 = __riscv_vloxei64_v_u64m1(src, so3, vl);
    const vuint64m1_t idx3 = __riscv_vle64_v_u64m1(inverse_index[carry[c3]], vl);
    const vuint64m1_t data3 = __riscv_vrgather_vv_u64m1(src3, idx3, vl);

    const vuint64m1_t doff0 = __riscv_vadd_vx_u64m1(strides, column[c0] * sizeof(uint64_t), vl);
    __riscv_vsoxei64_v_u64m1(dst, doff0, data0, vl);
    const vuint64m1_t doff1 = __riscv_vadd_vx_u64m1(strides, column[c1] * sizeof(uint64_t), vl);
    __riscv_vsoxei64_v_u64m1(dst, doff1, data1, vl);
    const vuint64m1_t doff2 = __riscv_vadd_vx_u64m1(strides, column[c2] * sizeof(uint64_t), vl);
    __riscv_vsoxei64_v_u64m1(dst, doff2, data2, vl);
    const vuint64m1_t doff3 = __riscv_vadd_vx_u64m1(strides, column[c3] * sizeof(uint64_t), vl);
    __riscv_vsoxei64_v_u64m1(dst, doff3, data3, vl);
  }
  __asm__ volatile("fence rw, rw" ::: "memory");
}


/* Wavefront software-pipelined 2-column kernel (fixed VLEN=512, R=8, C=512).
 *
 * Unlike automorph_2d_indexed_s2_rvv (where clang reuses v9 for both column
 * gathers, creating a WAR chain gather0->permute0->gather1->permute1), each
 * column of the stage group owns a private vector-register set:
 *
 *   col0: idx=v9  src=v10  data=v11  addr=v12
 *   col1: idx=v13 src=v14  data=v15  addr=v16
 *   shared: strides=v8
 *
 * Steady-state schedule (both gathers issued before either permute):
 *   gather col0 (vloxei v10), gather col1 (vloxei v14)
 *   permute col0 (vrgather v11), permute col1 (vrgather v15)
 *   store col0 (vsoxei), store col1 (vsoxei)
 *
 * Hand-written so that the assembly demonstrates intentional cross-column
 * interleaving rather than compiler register reuse. */
void automorph_2d_wavefront_rvv(const uint64_t *src, uint64_t *dst, uint32_t n) {
  if (n != 4096U) { automorph_2d_indexed_s2_rvv(src, dst, n); return; }
  /* Wavefront software-pipelined 2-column kernel.  Each column owns private
   * vector registers; both gathers issue before either permute, and the two
   * stores trail the permutes.  This removes the compiler's v9 reuse (WAR
   * chain) present in automorph_2d_indexed_s2_rvv. */
  uint64_t *carry_rw = carry;
  uint64_t *column_rw = column;
  asm volatile(
      "vsetivli zero, 8, e64, m1, ta, ma\n"
      "li a7, 4096\n"
      "li a6, 0\n"
      "vle64.v v8, (%4)\n"           /* strides from stride_offsets */
      "1:\n"
      "ld t0, 0(%2)\n"              /* carry[c0] */
      "slli t0, t0, 6\n"
      "add t1, %5, t0\n"            /* &inverse_index[carry[c0]] */
      "vle64.v v9, (t1)\n"          /* idx0 */
      "vadd.vx v12, v8, a6\n"       /* so0 = strides + c0*8 */
      "vloxei64.v v10, (%0), v12\n" /* src0 gathered */
      "ld t0, 8(%2)\n"              /* carry[c0+1] */
      "slli t0, t0, 6\n"
      "add t1, %5, t0\n"
      "vle64.v v13, (t1)\n"         /* idx1 */
      "addi t1, a6, 8\n"
      "vadd.vx v16, v8, t1\n"       /* so1 */
      "vloxei64.v v14, (%0), v16\n" /* src1 gathered (private vd) */
      "vrgather.vv v11, v10, v9\n"  /* data0 */
      "vrgather.vv v15, v14, v13\n" /* data1 */
      "ld t0, 0(%3)\n"              /* column[c0] */
      "slli t0, t0, 3\n"
      "vadd.vx v12, v8, t0\n"       /* doff0 */
      "vsoxei64.v v11, (%1), v12\n"
      "ld t0, 8(%3)\n"              /* column[c0+1] */
      "slli t0, t0, 3\n"
      "vadd.vx v16, v8, t0\n"       /* doff1 */
      "vsoxei64.v v15, (%1), v16\n"
      "addi a6, a6, 16\n"
      "addi %2, %2, 16\n"
      "addi %3, %3, 16\n"
      "bne a6, a7, 1b\n"
      "fence rw, rw\n"
      :
      : "r"(src), "r"(dst), "r"(carry_rw), "r"(column_rw),
        "r"(stride_offsets), "r"(inverse_index)
      : "memory", "a6", "a7", "t0", "t1",
        "v8", "v9", "v10", "v11", "v12", "v13", "v14", "v15", "v16");
}


/* S2 instruction order (gather0,permute0,gather1,permute1,store0,store1) but with
 * a private vector-register set per column, to separate the effect of register
 * privatization from the effect of the stage reordering used by the wavefront
 * kernel.  Register map identical to automorph_2d_wavefront_rvv. */
void automorph_2d_priv_rvv(const uint64_t *src, uint64_t *dst, uint32_t n) {
  if (n != 4096U) { automorph_2d_indexed_s2_rvv(src, dst, n); return; }
  uint64_t *carry_rw = carry;
  uint64_t *column_rw = column;
  asm volatile(
      "vsetivli zero, 8, e64, m1, ta, ma\n"
      "li a7, 4096\n"
      "li a6, 0\n"
      "vle64.v v8, (%4)\n"
      "1:\n"
      "ld t0, 0(%2)\n"
      "slli t0, t0, 6\n"
      "add t1, %5, t0\n"
      "vle64.v v9, (t1)\n"          /* idx0 */
      "vadd.vx v12, v8, a6\n"
      "vloxei64.v v10, (%0), v12\n" /* src0 */
      "vrgather.vv v11, v10, v9\n"  /* data0 */
      "ld t0, 8(%2)\n"
      "slli t0, t0, 6\n"
      "add t1, %5, t0\n"
      "vle64.v v13, (t1)\n"         /* idx1 */
      "addi t1, a6, 8\n"
      "vadd.vx v16, v8, t1\n"
      "vloxei64.v v14, (%0), v16\n" /* src1 */
      "vrgather.vv v15, v14, v13\n" /* data1 */
      "ld t0, 0(%3)\n"
      "slli t0, t0, 3\n"
      "vadd.vx v12, v8, t0\n"
      "vsoxei64.v v11, (%1), v12\n"
      "ld t0, 8(%3)\n"
      "slli t0, t0, 3\n"
      "vadd.vx v16, v8, t0\n"
      "vsoxei64.v v15, (%1), v16\n"
      "addi a6, a6, 16\n"
      "addi %2, %2, 16\n"
      "addi %3, %3, 16\n"
      "bne a6, a7, 1b\n"
      "fence rw, rw\n"
      :
      : "r"(src), "r"(dst), "r"(carry_rw), "r"(column_rw),
        "r"(stride_offsets), "r"(inverse_index)
      : "memory", "a6", "a7", "t0", "t1",
        "v8", "v9", "v10", "v11", "v12", "v13", "v14", "v15", "v16");
}

void automorph_precomp_rvv(uint64_t *dst, const uint64_t *src, const uint32_t *precomp, uint32_t n) {
  for(uint32_t j=0;j<n;) { size_t vl=__riscv_vsetvl_e64m2(n-j); vuint32m1_t i=__riscv_vle32_v_u32m1(precomp+j,vl); vuint64m2_t o=__riscv_vzext_vf2_u64m2(i,vl); o=__riscv_vsll_vx_u64m2(o,3,vl); __riscv_vse64_v_u64m2(dst+j,__riscv_vloxei64_v_u64m2(src,o,vl),vl); j+=vl; }
}
