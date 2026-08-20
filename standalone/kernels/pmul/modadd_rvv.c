#include <riscv_vector.h>
#include <stdint.h>
#include <stddef.h>
#include "modadd_rvv.h"
#ifdef PROFILE_CYCLES
#include "../automorph/profile_counters.h"
extern uint64_t g_prof_modadd;
#endif

/*
 * modadd_rvv_u64 — 向量模加
 *
 * 要求 a[i], b[i] < q（NoCheck 语义），因此 sum = a+b < 2q。
 *
 * 算法（无分支，纯 vadd/vsub/vminu）：
 *   sum  = a + b
 *   sub  = sum - q          （若 sum < q，无符号下溢为大数）
 *   out  = vminu(sum, sub)
 *
 * 正确性：
 *   sum >= q → sub = sum-q < q ≤ sum       → vminu = sub = sum-q ✓
 *   sum < q  → sub = sum-q+2^64 >> q > sum → vminu = sum         ✓
 *
 * LMUL=m4：VLEN=512 时每次处理 32 个 uint64 元素。
 * 注入点：poly-impl.h PolyImpl<VecType>::operator+=
 *
 * 注：vmsgeu_vx 在 clang 18 的 riscv_vector.h 中未提供；
 *     vsub+vminu 方案完全等价且只需标准算术指令。
 */
void modadd_rvv_u64(uint64_t *a, const uint64_t *b, uint64_t *out,
                    size_t n, uint64_t q) {
#ifdef PROFILE_CYCLES
    uint64_t _t0 = _prof_rdcycle();
#endif
    size_t j = 0;
    while (j < n) {
        size_t vl        = __riscv_vsetvl_e64m4(n - j);
        vuint64m4_t v_a  = __riscv_vle64_v_u64m4(a + j, vl);
        vuint64m4_t v_b  = __riscv_vle64_v_u64m4(b + j, vl);
        vuint64m4_t v_s  = __riscv_vadd_vv_u64m4(v_a, v_b, vl);
        vuint64m4_t v_r  = __riscv_vsub_vx_u64m4(v_s, q, vl);  /* sum-q，下溢时为大数 */
        vuint64m4_t v_o  = __riscv_vminu_vv_u64m4(v_s, v_r, vl); /* min(sum, sum-q) */
        __riscv_vse64_v_u64m4(out + j, v_o, vl);
        j += vl;
    }
#ifdef PROFILE_CYCLES
    const uint64_t elapsed = _prof_rdcycle() - _t0;
    g_prof_modadd += elapsed;
    prof_record_leaf(PROF_LEAF_MODADD, elapsed, n);
#endif
}

/*
 * modsub_rvv_u64 — 向量模减
 *
 * 要求 a[i], b[i] < q。
 *
 * 算法（无分支，纯 vsub/vadd/vminu）：
 *   diff = a - b             （a < b 时无符号下溢为大数）
 *   fix  = diff + q          （若 a >= b，fix = a-b+q ∈ [q, 2q)）
 *   out  = vminu(diff, fix)
 *
 * 正确性：
 *   a >= b → diff = a-b ∈ [0,q)；fix = a-b+q ∈ [q,2q) > diff
 *            → vminu = diff = a-b                      ✓
 *   a < b  → diff = 2^64-(b-a)（大数，> q）
 *             fix  = 2^64-(b-a)+q ≡ q-(b-a) ∈ [1,q)  （mod 2^64，因 b-a < q）
 *            → vminu = fix = q-(b-a) = a-b+q           ✓
 *
 * LMUL=m4，注入点：poly-impl.h PolyImpl<VecType>::operator-=
 */
void modsub_rvv_u64(uint64_t *a, const uint64_t *b, uint64_t *out,
                    size_t n, uint64_t q) {
#ifdef PROFILE_CYCLES
    uint64_t _t0 = _prof_rdcycle();
#endif
    size_t j = 0;
    while (j < n) {
        size_t vl        = __riscv_vsetvl_e64m4(n - j);
        vuint64m4_t v_a  = __riscv_vle64_v_u64m4(a + j, vl);
        vuint64m4_t v_b  = __riscv_vle64_v_u64m4(b + j, vl);
        vuint64m4_t v_d  = __riscv_vsub_vv_u64m4(v_a, v_b, vl);  /* 下溢时为大数 */
        vuint64m4_t v_f  = __riscv_vadd_vx_u64m4(v_d, q, vl);    /* diff+q */
        vuint64m4_t v_o  = __riscv_vminu_vv_u64m4(v_d, v_f, vl); /* min(diff, diff+q) */
        __riscv_vse64_v_u64m4(out + j, v_o, vl);
        j += vl;
    }
#ifdef PROFILE_CYCLES
    const uint64_t elapsed = _prof_rdcycle() - _t0;
    g_prof_modadd += elapsed;
    prof_record_leaf(PROF_LEAF_MODSUB, elapsed, n);
#endif
}
