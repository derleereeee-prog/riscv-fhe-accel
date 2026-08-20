# SwitchCRTBasis RVV 优化任务

## 背景

Profiling（2026-05-24）显示 EvalRotate 的时间分布：
- Other（digit decomp 等）：79.0%  ← 主要瓶颈
- NTT：10.8%  ← 已 RVV 优化
- Barrett：5.7%  ← 已 RVV 优化
- Automorph：4.5%  ← 已 RVV 优化

"Other" 的主体是 `ApproxSwitchCRTBasis` / `SwitchCRTBasis`（DCRTPolyImpl 的 CRT 基转换），
是 Hybrid Keyswitch 的核心步骤，当前完全标量。

## 接入点

```cpp
// openfhe-development/src/core/include/lattice/hal/default/dcrtpoly-impl.h:910
// ApproxSwitchCRTBasis — 热点函数，ModUp 路径调用
// 当前走 HAVE_INT128 + clang 路径：系数优先（ri 为外层），每个系数做 sizeQ 个标量 Mul128 + Barrett
```

## 标量热点代码（现状）

```cpp
for (uint32_t ri = 0; ri < ringDim; ++ri) {
    for (uint32_t i = 0; i < sizeQ; ++i) {
        xQHatInvModq[i] = m_vectors[i][ri].ModMulFastConst(...)  // 标量 Barrett
        for (uint32_t j = 0; j < sizeP; ++j)
            sum[j] += Mul128(xQHatInvModq[i], QHatModp[i][j])   // 128-bit 标量 MAC
    }
    for (uint32_t j = 0; j < sizeP; ++j)
        ans[j][ri] = BarrettUint128ModUint64(sum[j], pj, mu[j])  // 128-bit Barrett
}
```

问题：外层 ri 无法向量化，内层每次处理单个系数。

## 向量化思路

改为 limb 优先 + 系数向量化：

```
Pass 1（对每个输入 limb i，向量化 ri）：
    x[i][0..N] = src[i][0..N] × QHatInvModq[i]  mod qi  (vector Barrett)

Pass 2（对每个输出 limb j，内层循环向量化 ri）：
    for j = 0..sizeP:
        acc_lo[N] = 0, acc_hi[N] = 0
        for i = 0..sizeQ:
            acc128[N] += x[i][N] × QHatModp[i][j]  (vmulhu + vmul + 128-bit 加法 + carry)
        dst[j][N] = Barrett128_reduce(acc128[N])    (向量 BarrettUint128ModUint64)
```

RVV 关键指令：
- Step 1: `vmulhu_vx` + `vmul_vx` + 条件减（ModMulFastConst 向量版）
- Step 2 MAC: `vmulhu_vx` (高位) + `vmul_vx` (低位) + `vadd_vv` + `vmsltu` (carry 检测)
- Step 2 Barrett: 映射 BarrettUint128ModUint64 的每个标量 op 到 `vmulhu` / `vmul` / `vadd`

## 实现文件

- `decomp/switch_crt_basis_rvv.h` — C 函数声明（extern "C" 保护）
- `decomp/switch_crt_basis_rvv.c` — RVV 实现
- `decomp/Makefile` — 编译到 `decomp/bin/switch_crt_basis_rvv.o`

## 注入方式（不修改 OpenFHE 源码）

和 automorph 一样，直接 patch `openfhe-install` 里的安装头文件：
`openfhe-install/include/openfhe/core/lattice/hal/default/dcrtpoly-impl.h`

**但存在一个关键差异（和 automorph 不同）：**

- `AutomorphismTransform`（automorph 的接入点）在 benchmark 编译时会被重新实例化
  → 新的 WEAK 符号覆盖 `.a` 的旧 WEAK 符号 → 注入生效
- `ApproxSwitchCRTBasis` 在 benchmark 编译时**不会**自动重新实例化（调用链全在 PKE .a 里）
  → benchmark binary 里有 `approx_switch_crt_basis_rvv` 的定义，但从未被调用

**解决方案：显式实例化 override 文件**

`decomp/dcrtpoly_approx_switch_rvv_override.cpp`：

```cpp
#include "openfhe.h"   // 包含 patched dcrtpoly-impl.h
namespace lbcrypto {
// explicit instantiation definition → STRONG 符号（不是 WEAK/COMDAT）
template DCRTPolyImpl<BigVector>
DCRTPolyImpl<BigVector>::ApproxSwitchCRTBasis(...) const;
}
```

编译成 `.o` 后，在链接命令里放在 `.a` **之前**，STRONG 符号覆盖 `.a` 里的 WEAK 符号。

**符号类型验证（from nm）：**
- `.a` 里：`W`（WEAK）— template implicit instantiation
- override.o 里：`T`（STRONG）— explicit instantiation definition
- STRONG 在 LLD 下覆盖 WEAK

## 文件结构

- `decomp/switch_crt_basis_rvv.h` — C 函数声明
- `decomp/switch_crt_basis_rvv.c` — RVV 实现
- `decomp/dcrtpoly_approx_switch_rvv_override.cpp` — 显式实例化 override
- `decomp/Makefile` — 编译规则

## 接口设计

```c
void approx_switch_crt_basis_rvv(
    const uint64_t * const * src,    // [sizeQ] 每个指向 N 个 uint64_t
    const uint64_t * inv,            // QHatInvModq [sizeQ]
    const uint64_t * precon,         // QHatInvModqPrecon [sizeQ]
    const uint64_t * qi,             // input moduli [sizeQ]
    const uint64_t * const * hat_modp, // hat_modp[i][j] = QHatModp[i][j], [sizeQ][sizeP]
    const uint64_t * mu_lo,          // modpBarrettMu low64 [sizeP]
    const uint64_t * mu_hi,          // modpBarrettMu high64 [sizeP]
    const uint64_t * pj,             // output moduli [sizeP]
    uint64_t * const * dst,          // [sizeP] 每个指向 N 个 uint64_t
    uint32_t N, uint32_t sizeQ, uint32_t sizeP
);
```

## 结果记录（待填）

| 操作 | scalar | RVV(Barrett+NTT+automorph) | RVV(+SwitchCRTBasis) |
|------|--------|---------------------------|----------------------|
| EvalRotate | 13,536,309 | 11,673,854 (1.16x) | 7,322,837 (1.85x vs scalar, 1.59x vs prev RVV) |
