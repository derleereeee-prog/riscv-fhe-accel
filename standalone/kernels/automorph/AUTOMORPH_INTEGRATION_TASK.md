# Automorph RVV 接入 OpenFHE 任务记录

## 背景与动机

Layer 2 benchmark 结果（2026-05-22）：
- EvalMult: scalar=5,043,490 → RVV=1,966,261，**2.56x**
- EvalRotate: scalar=13,536,309 → RVV=11,326,905，**仅 1.20x**

EvalRotate 加速比远低于预期。原因：
- EvalRotate 内部 = AutomorphismTransform + keyswitch
- automorph 之前只做了独立 benchmark，**从未 patch 进 OpenFHE**
- automorph 约占 EvalRotate 耗时 69%（之前 profile 数据）
- 两个版本都在跑 OpenFHE 原生标量 automorph，Barrett RVV 只加速了剩余的 31%

## 目标

将已有的 `automorph_rvv(src, dst, N, k)` 以 link-time injection 方式接入 OpenFHE，
与 Barrett 的接入方式完全对称。预期 EvalRotate 加速比从 1.20x 提升至 3x~5x。

## OpenFHE 中的接入点

```cpp
// openfhe-install/include/openfhe/core/lattice/hal/default/poly-impl.h:369
template <typename VecType>
PolyImpl<VecType> PolyImpl<VecType>::AutomorphismTransform(
        uint32_t k, const std::vector<uint32_t>& precomp) const {
    ...
    PolyImpl<VecType> tmp(m_params, m_format, true);
    uint32_t n = m_params->GetRingDimension();
    for (uint32_t j = 0; j < n; ++j)
        (*tmp.m_values)[j] = (*m_values)[precomp[j]];  // ← 热点
    return tmp;
}
```

注意：此函数只在 `Format::EVALUATION`（NTT 域）中调用，k 是置换指数（奇数）。

## 两条实现路径

### 路径 A：2D HFAuto（在线计算索引）

```c
// automorph/automorph_rvv.c
// Scatter 模式：dst[(i*k)%N] = src[i]
// 特点：在线计算 (i*k)%N，利用 N=2^n / k 奇数结构，LMUL=m1
// 适用：Layer 1 standalone（无 precomp 表时）
void automorph_rvv(const uint64_t *src, uint64_t *dst, uint32_t N, uint32_t k);
```

### 路径 B：Precomp Gather（查表，OpenFHE 专用）

```c
// 待实现（参考 automorph-rvv.h 的 inline 实现，需要改成独立 .c）
// Gather 模式：dst[j] = src[precomp[j]]
// 特点：直接查 OpenFHE 的 precomp 表，顺序写 dst，LMUL=m2，无需 vmul
// 适用：OpenFHE integration（precomp 表已由 PrecomputeAutoMap 预算好）
void automorph_precomp_gather(const uint64_t *src, uint64_t *dst,
                               uint32_t n, const uint32_t *precomp);
```

### 两条路径的关系

| | 路径 A (2D HFAuto) | 路径 B (Precomp Gather) |
|-|-------------------|------------------------|
| 核心 RVV 指令 | vsoxei64（随机散射写）| vloxei64 + vse64（顺序写）|
| LMUL | m1（8 elem/op） | m2（16 elem/op）|
| 需要 precomp 表 | 否（在线算）| 是（查表）|
| 适用层次 | Layer 1 standalone | OpenFHE integration |
| 索引计算开销 | vmul + mask（per element）| 无（直接用 precomp）|

两者**互斥不叠加**：precomp 表中已存了 `(j*k)%N` 的结果，路径 A 的全部价值正是在没有 precomp 表时高效计算这个值。在 OpenFHE 中用路径 B 不会损失路径 A 的任何算法成果。

**当前状态**：路径 A (`automorph_naive_rvv`) 已接入 OpenFHE，但因为 vmul 开销 + 模板缓存问题，反而比标量 precomp 路径略慢。路径 B 尚未以 .c 文件形式实现。

**与 Barrett 的对比：**

| 项目 | Barrett | Automorph (路径 B) |
|------|---------|-------------------|
| 接入文件 | `mubintvecnat.h` | `poly-impl.h` |
| 接入方式 | link-time injection | link-time injection |
| RVV 核心指令 | vmulhu + 位移 | vloxei64 + vse64 |
| 是否需要重编译 OpenFHE | 否（模板，已在编译时内联）| **是**（模板实例化已在 .a 中） |

## 修改记录

### 2026-05-23 — 正式接入

**决策**：放弃新写的 `automorph_precomp_rvv`（gather 模式），改用已有的
`automorph_rvv`（scatter 模式），避免重复实现。

**已删除文件：**
- `automorph/automorph_precomp_rvv.c`
- `automorph/automorph_precomp_rvv.h`
- `automorph/automorph_precomp_scalar.c`

**修改文件：**
- `automorph/automorph.h`：添加 `extern "C"` 保护，使 C++ 可以包含此头文件
- `automorph/Makefile`：删除 precomp 相关目标，恢复干净状态
- `openfhe-install/.../poly-impl.h`：
  - include 从 `automorph_precomp_rvv.h` → `automorph.h`
  - 调用从 `automorph_precomp_rvv(src, dst, precomp.data(), n)` → `automorph_rvv(src, dst, n, k)`
- `benchmark/Makefile`：AUTOMORPH_RVV 从 `automorph-precomp-rvv.o` → `automorph_rvv.o`

**构建结果：**
- `automorph/bin/automorph_rvv.o`：编译成功（无错误）
- `benchmark/bin/small_rvv/bench_rotate`：链接成功（含 barrett-rvv.o + automorph_rvv.o）


---

## 结果记录

| 操作 | scalar | RVV (Barrett only) | RVV (Barrett + automorph_rvv, 未生效) | RVV (Barrett + automorph_naive_rvv, 已生效) |
|------|--------|--------------------|---------------------------------------|----------------------------------------------|
| EvalRotate | 13,536,309 | 11,326,905 (1.20x) | 11,380,967 (1.19x) | 11,673,854 (1.16x) |

### Profiling 结果（2026-05-23，automorph_naive_rvv 生效后）

```
Total:        11,754,283 cyc  100.0%
Automorph:       534,593 cyc    4.5%   ← 首次非零
NTT (all):     1,264,625 cyc   10.8%
Barrett:         665,874 cyc    5.7%
CRTDecompose:          0 cyc    0.0%   ← 未插桩
Other:         9,289,191 cyc   79.0%   ← digit decomp + misc
```

## 分析

### 为什么 automorph_rvv 之前没有效果（1.19x ≈ Barrett only）

根本原因：**模板实例化时序问题**。

`openfhe-install` 在我们修改 `poly-impl.h` **之前**就已编译。`PolyImpl<NativeVector>::AutomorphismTransform(k, precomp)` 的模板实例化已经在 `.a`（弱符号 `W`）里，不包含 `automorph_rvv` 调用。链接时使用的是库里的旧实例化，头文件的改动无效。`automorph_rvv` 在 binary 中存在但从未被调用（objdump 确认）。

**对比 Barrett**：`mubintvecnat.h` 改的是 inline 函数，在编译 openfhe-install **时**就已内联到每个调用点，库的 `.o` 里有 `call barrett_mul_rvv_u64m1`。

**修复方式**：重编译 openfhe-install，使 `.a` 里包含 `automorph_naive_rvv` 调用。

### automorph_naive_rvv 实际略慢于标量 precomp（4.5% → 净增 ~200K 周期）

- 标量 precomp 路径：`dst[j] = src[precomp[j]]`，纯索引取值，无额外计算
- `automorph_naive_rvv`：先做 `mod_inverse(k, N)`（O(N) 暴力），再 vmul + vloxei64 + vse64
- 对 N=4096 实际慢于标量 precomp，导致 EvalRotate 从 1.19x 降至 1.16x

**结论**：`automorph_naive_rvv` 对这个 precomp 路径并不合适。正确的 RVV 实现应直接使用 precomp table（`dst[j] = src[precomp[j]]` 的 RVV gather 版本，无需 vmul），但需要新写函数。

### EvalRotate 主要瓶颈：Other 79%

无论 automorph 方向如何，主要时间在 Other（digit decomp + misc）79%。

| 操作 | 内部构成 | 加速比 |
|------|---------|--------|
| `EvalMult(ct, pt)` | NTT 域点乘（纯 Barrett，无 keyswitch） | 2.56x |
| `EvalRotate(ct, 1)` | automorph + keyswitch | 1.16x |

EvalRotate keyswitch 的各阶段：
1. Digit decomposition（`ModDecompInt` / `KeySwitchHybridExt`）— **纯标量，未向量化，~79%**
2. Forward NTT — RVV 加速（10.8%）
3. Barrett 乘法 + 累加 — RVV 加速（5.7%）
4. Inverse NTT + modulus switch — RVV 加速（包含在 NTT 计数中）

**下一步方向**：digit decomposition（79%）是唯一还有大空间的优化目标。
