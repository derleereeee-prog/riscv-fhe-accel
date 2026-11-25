#ifndef POLY_MAC_VECTOR_CORE_H
#define POLY_MAC_VECTOR_CORE_H
#include <riscv_vector.h>
/* Barrett core — identical to barrett_rvv.c, static to this TU */
static vuint64m1_t barrett_mul_vl(
        vuint64m1_t va, vuint64m1_t vb,
        vuint64m1_t vmu, vuint64m1_t vq,
        int n_shift, int n7, int n64, int n764,
        size_t vl)
{
    vuint64m1_t hi_ab = __riscv_vmulhu_vv_u64m1(va, vb, vl);
    vuint64m1_t lo_ab = __riscv_vmul_vv_u64m1(va, vb, vl);

    vuint64m1_t x1 = __riscv_vor_vv_u64m1(
                         __riscv_vsrl_vx_u64m1(lo_ab, n_shift, vl),
                         __riscv_vsll_vx_u64m1(hi_ab, n64, vl), vl);

    vuint64m1_t hi2 = __riscv_vmulhu_vv_u64m1(x1, vmu, vl);
    vuint64m1_t lo2 = __riscv_vmul_vv_u64m1(x1, vmu, vl);

    vuint64m1_t q_est;
    if (n7 < 64) {
        q_est = __riscv_vor_vv_u64m1(
                    __riscv_vsrl_vx_u64m1(lo2, n7, vl),
                    __riscv_vsll_vx_u64m1(hi2, n764, vl), vl);
    } else {
        /* (hi2:lo2) >> n7 when n7 >= 64.  CKKS 60-bit moduli use
         * n7=65, so the low 64-bit result is simply hi2 >> 1. */
        q_est = __riscv_vsrl_vx_u64m1(hi2, n7 - 64, vl);
    }

    vuint64m1_t q_rnd = __riscv_vmul_vv_u64m1(q_est, vq, vl);
    vuint64m1_t res   = __riscv_vsub_vv_u64m1(lo_ab, q_rnd, vl);

    /* M1 product C1/C2: no predicate-mediated correction. */
    vuint64m1_t tmp = __riscv_vsub_vv_u64m1(res, vq, vl);
    res = __riscv_vminu_vv_u64m1(res, tmp, vl);
    tmp = __riscv_vsub_vv_u64m1(res, vq, vl);
    res = __riscv_vminu_vv_u64m1(res, tmp, vl);

    return res;
}

#endif
