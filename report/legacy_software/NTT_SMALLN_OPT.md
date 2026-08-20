> ⚠️ **本文前提("NTT 1× / 架构墙")已被推翻**：N=1024 NTT 真实加速 7.04×，之前的 1×
> 是 scalar 基线被向量 NTT 注入污染所致，非架构限制。权威修正见
> **REPORT_2026-06-06_BASELINE_FIX.md**。本文 batch/j-vec 实验数据仍有效,但"架构墙"结论作废。

# NTT 小参数优化：TFHE N=1024 加速方案

**日期：2026-05-31**
**平台：RISC-V RVV（VLEN=512），gem5 O3CPU**

---

## 一、问题描述

TFHE STD128 使用 N=1024，实测 RVV NTT 加速比为 **1.00×**（无加速）。
CKKS 使用 N=4096，同一代码得到 **2×** 加速。

### 根因：strided store 代价 vs. 向量迭代次数

`ntt_korn_lambiote_vector` 的输出写入全部使用 `vsse64`（stride=16，即跨越 2 个 `uint64_t`）。

在 gem5 O3CPU 模拟器中，`vsse64 vl=8` 被模拟为 8 次独立标量 store（与 8 次 scalar store 等价）。这是算法固有的访存布局，与 N 无关。

| 参数 | N=1024 | N=4096 |
|------|--------|--------|
| 每阶段向量迭代次数 | **64** | **256** |
| strided store 固定 overhead | 与 64 次计算相当 | 被 256 次计算充分摊销 |
| 实测 RVV 加速比 | **1.00×** | **~2×** |

**结论**：每阶段向量迭代次数 < ~128 时，strided store overhead 完全抵消 SIMD 收益。

---

## 二、方案比较

### 方案 0（已实现）：批量 B=8 多项式，interleaved 布局

每次 butterfly 处理 8 个多项式同一位置，使用 unit-stride store。

**结果**：1.18×。

**瓶颈**：大 m 阶段（m=256, 512）每个 j 值需单独 broadcast W 标量（512 次），
而 Korn-Lambiote 每次 vle64 加载 8 个 W（64 次）。W 加载开销完全抵消 store 收益。

### 方案 A（本文实现）：j 维度向量化，单多项式，Standard DIT

对单个多项式，向量化处理 j 维度（butterfly twiddle factor 的下标）。

**核心访存模式**：对于 m ≥ vl=8 的所有阶段，j=jb..jb+7 对应的数据是：
- `data[ko+jb .. ko+jb+7]`：连续，unit-stride ✓
- `data[ko+jb+m .. ko+jb+m+7]`：连续，unit-stride ✓
- `W[m+jb .. m+jb+7]`：连续，unit-stride ✓

对于 m < vl=8 的阶段（m=1,2,4），使用 vl=m 的部分向量（退化到 1x/2x/4x 并行）。

```
m=1  (1 stage): vl=1, scalar butterfly, 512 iterations/stage
m=2  (1 stage): vl=2, 256 iterations, 2× parallelism
m=4  (1 stage): vl=4, 128 iterations, 4× parallelism
m=8..512 (7 stages): vl=8, all unit-stride loads & stores, ~8× parallelism
```

**与方案 0 的关键区别**：
- 方案 0：B 个多项式跨 j（W broadcast × m 次）
- 方案 A：1 个多项式沿 j 向量化（W vector load × m/8 次）→ W 加载代价减少 8×

### 方案 B（未实现）：Radix-4 NTT

将 10 个阶段压缩为 5 个，每阶段迭代次数从 64→128，接近 overhead 临界点。
实现复杂度中等，预计 1.5-2×。

### 方案 C（未实现）：算法层优化

修改 OpenFHE `AddToAccCGGI`，使 accumulator 保持 NTT 域，减少 NTT 次数。
复杂度高，但可消除 50%+ 的 NTT 调用。

---

## 三、方案 A：访存模式分析

以 N=1024, VLEN=512（vl=8, 64-bit 元素）为例。

### m=512（最后一个正变换阶段）

- j 块：j=0,8,16,...,504（64 个块）
- 每块：ko=0（N=1024, span=1024, 只有 ko=0）
  - U = data[jb..jb+7]，stride=1 ✓
  - V = data[jb+512..jb+519]，stride=1 ✓
  - W = W_table[512+jb..519+jb]，stride=1 ✓

### m=256

- j 块：j=0,8,...,248（32 个块）
- 每块：ko=0,512（2 个 k-offset）
  - ko=0: U=data[jb..jb+7], V=data[jb+256..jb+263] ✓
  - ko=512: U=data[512+jb..519+jb], V=data[768+jb..775+jb] ✓

### m=1（第一个正变换阶段，受限情况）

- j=0（只有 1 个 j），vl=1（标量）
- ko=0,2,4,...,1022（512 次标量 butterfly）
- 无向量化，退化为标量

### 性能估算

| 阶段 | vl | 每阶段向量 ops（估算）| 理论加速 |
|------|----|--------------------|---------|
| m=1  | 1  | ~512 (scalar)       | 1×      |
| m=2  | 2  | ~256               | ~2×     |
| m=4  | 4  | ~128               | ~4×     |
| m=8..512 | 8 | ~64×7 = 448    | ~8×     |

标量基线每 NTT：~6,667 cycles（实测）
理论加速：6667 / (667 + 334 + 167 + 7×83) ≈ 6667/1749 ≈ 3.8×
实际预期（含 pipeline overhead）：**2.0-2.5×**

---

## 四、TFHE 整体影响

| 操作 | 次数 | Scalar | Korn-Lam RVV | j-vec RVV（预估）|
|------|------|--------|-------------|-----------------|
| NTT(1024) | 3018 | 40.2M | 40.2M (1×)  | ~16-20M (2-2.5×) |
| ModMul(1024) | 6036 | 110.8M | 33.2M (3.34×) | 33.2M (不变) |
| **合计** | | **151M** | **73.4M (2.06×)** | **49-53M (~3.0×)** |

若 j-vec 实现 2.5× NTT 加速，TFHE gate bootstrap 总加速比从 2.0× 提升至 **~2.9×**。

---

## 四·五、方案 A gem5 实测结果（2026-05-31）

```
Korn-Lambiote  (3018 reps fwd+inv): per-NTT = 6,658 cyc
J-vec DIT/DIF  (3018 reps fwd+inv): per-NTT = 11,174 cyc
Speedup: 0.60x  (j-vec vs Korn-Lambiote)
Forward correctness: FAIL
Roundtrip correctness: FAIL
```

**结论：方案 A 无效，比 Korn-Lambiote 慢 1.67×。**

### 性能失败根因

读取 `ntt-rvv.cpp` 源码后发现，Korn-Lambiote **不是**标准 DIT（从 m=1 增长的 Cooley-Tukey），而是一种特殊的向量化算法：

| 阶段 | Korn-Lambiote 行为 | j-vec DIT 行为 |
|------|-------------------|---------------|
| m=1 (Stage A) | 全 vl=8 处理距离 N/2 的蝴蝶对，广播 W[1] | vl=1（标量），处理距离 1 的蝴蝶对 |
| m=2,4 (Stage B) | 全 vl=8，vrgather 取 W | vl=2/4（部分向量） |
| m≥8 (Stage C) | 全 vl=8，vsse64 strided store | 全 vl=8，vse64 unit-stride ✓ |

**核心问题**：所有阶段 Korn-Lambiote 使用 vl=8 全宽向量（SIMD 吞吐最大化），而 j-vec 在 m=1,2,4 退化到 vl=1/2/4（接近标量）。这三个阶段占总工作量的 30%，但 j-vec 在这里几乎没有 SIMD 收益。

Stage C（m≥8，占 70% 工作量）j-vec 确实有 unit-stride store 优势，但被小 m 阶段的计算效率损失抵消。

### 正确性失败根因

Korn-Lambiote Stage A 的实际行为（处理距离为 N/2 的对，W[1] 广播）与标准 DIT m=1 的语义完全不同。两者 twiddle 表虽都用 `W[m+j]` 记法，但 Korn-Lambiote 是在一种特殊中间交错格式（stride=2 interleaved）上操作，不与标准 DIT 的自然序互换。

### 关键结论

**VLEN=512 下 N=1024 NTT 的向量化存在根本矛盾**：

- 要完全向量化，需要 vl=8 处理所有阶段（Korn-Lambiote 已做到）
- 消除 strided store 需要改变数据格式，但任何格式改变都破坏小 m 阶段的全宽向量化
- Korn-Lambiote 已是此约束下的局部最优解

**TCHES 2025 论文不做 TFHE NTT 优化的原因已实验证实。**

---

## 五、实现文件

| 文件 | 内容 |
|------|------|
| `ntt/ntt_j_vec_rvv.c` | j 维度向量化 DIT 正变换 + GS DIF 逆变换 |
| `ntt/ntt-rvv.h` | 新增函数声明 |
| `ntt/Makefile` | 新增 `bin/ntt_j_vec_rvv.o` 目标 |
| `benchmark/bench_ntt_j_vec.cpp` | 对比 Korn-Lambiote vs j-vec，含正确性验证 |
| `benchmark/Makefile` | 新增 `run_rvv_ntt_j_vec` 目标 |

---

## 六、已知限制

1. **m=1 阶段退化为标量**：该阶段占 ~10% 工作量，无向量化。
   改进：可用专门的 stride-2 gather（`vlse64` stride=16）处理，但会遇到和 Korn-Lambiote 相同的 strided-load 问题。接受现状。

2. **与 Korn-Lambiote 的正确性兼容性**：
   OpenFHE 的 `rootOfUnityTable` 按 `W[m+j]` 索引。
   方案 A 使用相同索引约定，但需实测验证输出与 `poly.SetFormat` 一致。

3. **片上替换（link-time injection）**：
   当前方案 A 仅作为独立 benchmark。若正确性验证通过，可以修改 `poly-impl.h`
   注入 `ntt_j_vec_forward_rvv` 替换 `ntt_korn_lambiote_vector`，使 TFHE 自动受益。
