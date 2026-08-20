#include "barrett_rvv.h"
#include <riscv_vector.h>
#ifdef PROFILE_CYCLES
#include "../automorph/profile_counters.h"
extern uint64_t g_prof_barrett_scalar;
#endif

/*
 * barrett_mul_scalar_rvv_u64m1 — 向量 × 标量 Barrett 模乘
 *
 * a[i] = a[i] * b mod q，b 为同一标量，原地写回。
 *
 * 与 barrett_mul_rvv_u64m1（向量×向量）的唯一区别：
 *   vmulhu/vmul 的第二操作数从 vle64(b+off) 改为 vx 标量广播。
 * 这省去了每次循环对 b 数组的 load，寄存器压力也更低。
 *
 * 注入点：mubintvecnat.h ModMulEq(const IntegerType& b)
 *         ← ApproxModDown 最后一步 ans[i] = (sub) * PInvModq[i]
 *
 * 参数含义与 barrett_mul_rvv_u64m1 完全相同；
 * 调用方按 n = GetMSB(q) - 2 计算后传入。
 */

static vuint64m1_t barrett_scalar_vl(
        vuint64m1_t va, uint64_t b,
        vuint64m1_t vmu, vuint64m1_t vq,
        int n_shift, int n7, int n64, int n764,
        size_t vl)
{
    vuint64m1_t hi_ab = __riscv_vmulhu_vx_u64m1(va, b, vl);
    vuint64m1_t lo_ab = __riscv_vmul_vx_u64m1(va, b, vl);

    vuint64m1_t x1 = __riscv_vor_vv_u64m1(
                         __riscv_vsrl_vx_u64m1(lo_ab, n_shift, vl),
                         __riscv_vsll_vx_u64m1(hi_ab, n64, vl), vl);

    vuint64m1_t hi2 = __riscv_vmulhu_vv_u64m1(x1, vmu, vl);
    vuint64m1_t lo2 = __riscv_vmul_vv_u64m1(x1, vmu, vl);

    vuint64m1_t q_est = __riscv_vor_vv_u64m1(
                            __riscv_vsrl_vx_u64m1(lo2, n7, vl),
                            __riscv_vsll_vx_u64m1(hi2, n764, vl), vl);

    vuint64m1_t q_rnd = __riscv_vmul_vv_u64m1(q_est, vq, vl);
    vuint64m1_t res   = __riscv_vsub_vv_u64m1(lo_ab, q_rnd, vl);

    vbool64_t m = __riscv_vmsgeu_vv_u64m1_b64(res, vq, vl);
    res = __riscv_vsub_vv_u64m1_mu(m, res, res, vq, vl);
    m   = __riscv_vmsgeu_vv_u64m1_b64(res, vq, vl);
    res = __riscv_vsub_vv_u64m1_mu(m, res, res, vq, vl);

    return res;
}

void barrett_mul_scalar_rvv_u64m1(
        uint64_t*  a,
        uint64_t   b,
        size_t     n,
        uint64_t   q, uint64_t mu,
        int n_shift, int n7, int n64, int n764)
{
#ifdef PROFILE_CYCLES
    uint64_t _t0 = _prof_rdcycle();
#endif
    for (size_t off = 0; off < n; ) {
        size_t vl = __riscv_vsetvl_e64m1(n - off);
        vuint64m1_t vmu = __riscv_vmv_v_x_u64m1(mu, vl);
        vuint64m1_t vq  = __riscv_vmv_v_x_u64m1(q,  vl);
        vuint64m1_t va  = __riscv_vle64_v_u64m1(a + off, vl);
        vuint64m1_t res = barrett_scalar_vl(va, b, vmu, vq,
                                             n_shift, n7, n64, n764, vl);
        __riscv_vse64_v_u64m1(a + off, res, vl);
        off += vl;
    }
#ifdef PROFILE_CYCLES
    const uint64_t elapsed = _prof_rdcycle() - _t0;
    g_prof_barrett_scalar += elapsed;
    prof_record_leaf(PROF_LEAF_BARRETT_SCALAR, elapsed, n);
#endif
}
