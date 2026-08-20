> ⚠️ **数字已过时（基线污染）**：本文 NTT 1× 与 TFHE 2.37× 均因 scalar 基线被向量 NTT
> 注入污染而失真。权威修正见 **REPORT_2026-06-06_BASELINE_FIX.md**：NTT 真实 7.04×、
> TFHE gate bootstrap 真实 ~4.48×。"NTT 架构墙/打平"等结论全部作废。

# TFHE BlindRotate RVV 化调研报告

**日期：2026-05-30**
**更新：2026-05-30 实测数据补充**
**平台：RISC-V RVV（VLEN=512），gem5 O3CPU 仿真**

---

## 一、调研目标

评估将 TFHE BlindRotate（门 bootstrapping 核心）向量化到 RVV 的可行性，分析：
1. 计算结构与热点内核
2. 与已完成 CKKS 工作的代码复用程度
3. 预期加速比与实现难度
4. 和 CKKS EvalRotate 的根本架构差异

---

## 二、OpenFHE TFHE 实现概述

### 2.1 代码位置

| 文件 | 内容 |
|------|------|
| `src/binfhe/lib/binfhe-base-scheme.cpp` | `EvalBinGate` → `BootstrapGateCore` 门评估入口 |
| `src/binfhe/lib/rgsw-acc.cpp` | `SignedDigitDecompose`（gadget 分解） |
| `src/binfhe/lib/rgsw-acc-cggi.cpp` | `EvalAcc` → `AddToAccCGGI`（BlindRotate 主循环） |
| `src/binfhe/lib/binfhecontext.cpp` | 参数集定义（STD128 等） |

### 2.2 STD128 参数集（标准 128 位安全）

参数表项：`{bits=27, cyclOrder=2048, latParam=503, modq=1024, Bg=512, ...}`

| 参数 | 值 | 说明 |
|------|-----|------|
| 环维度 N | **1024** | cyclOrder/2 = 2048/2 |
| LWE 维度 n | **503** | BlindRotate 外循环次数 |
| 大模数 Q | 2^27 附近的 NTT 素数 | 多项式系数存储为 64-bit |
| 小模数 q | 1024 | LWE 密文模数 |
| 进制 Bg | 512 = 2^9 | gadget 分解基底 |
| digitsG | ceil(27/9) = **3** | gadget 分解位数 |
| digitsG2 | (3-1)×2 = **4** | 每次 CMUX 用到的分解多项式数 |

---

## 三、BlindRotate 计算结构分析

### 3.1 调用链（含 PBS）

```
EvalBinGate(AND/OR/...)       EvalFunc(f)   EvalSign   EvalFloor
      ↓                            ↓
BootstrapGateCore             BootstrapFunc → BootstrapFuncCore
      ↓                            ↓
  LUT 初始化（阶梯函数）         LUT 初始化（任意 f(x) 编码）
      ↓                            ↓
      └──────────── EvalAcc ────────┘          ← 两者调用同一函数（binfhe-base-scheme.cpp L581 / L624）
                      ↓
             for i in [0..n-1]:               ← n=503，串行，data-dependent
                AddToAccCGGI(params, ek[i], a[i], acc)
```

**PBS（Programmable Bootstrapping）与门 bootstrapping 共享完全相同的热路径。**
差异仅在 LUT 初始化（构造一个 N=1024 的 NativeVector，代价可忽略）。
以下所有分析对门 BS 和 PBS 均适用。

### 3.2 AddToAccCGGI 每次迭代详解（N=1024，digitsG2=4）

```cpp
// Step 1: 将 acc 转换到系数域（2 次 INTT）
ct[0] = acc[0]; ct[0].SetFormat(COEFFICIENT);   // INTT(N=1024)
ct[1] = acc[1]; ct[1].SetFormat(COEFFICIENT);   // INTT(N=1024)

// Step 2: Signed gadget decomposition（纯标量循环）
SignedDigitDecompose(ct, dct);
// 对每个 k ∈ [0,N)，计算 ct[0][k] 和 ct[1][k] 的 4 个有符号数字

// Step 3: 数字多项式前向 NTT（4 次 NTT）
for i in [0..digitsG2): dct[i].SetFormat(EVALUATION);   // 4× NTT(N=1024)

// Step 4: NTT 域内积（8 次逐元素乘法，for ek1 和 ek2 各 4 次）
tmp = dct[0]*ev1[0][0]; for(i=1..4): tmp += dct[i]*ev1[i][0];  // acc[0] ← ek1
tmp = dct[0]*ev1[0][1]; for(i=1..4): tmp += dct[i]*ev1[i][1];  // acc[1] ← ek1
// 对 ek2（负单项式方向）重复

// Step 5: 单项式乘法（4 次逐元素乘法）
acc[0] += tmp *= monomial;    // X^a_i 旋转
acc[1] += tmp *= monomial;
acc[0] += tmp *= monomialNeg; // X^{-a_i} 旋转
acc[1] += tmp *= monomialNeg;
```

### 3.3 完整 gate bootstrap 操作量（STD128，n=503 次迭代）

| 操作 | 次数 | 规模 |
|------|------|------|
| INTT(N=1024) | 2×503 = **1006** | 从 EVALUATION 转系数域 |
| 前向 NTT(N=1024) | 4×503 = **2012** | gadget 数字 NTT |
| **NTT 合计** | **3018** | — |
| 逐元素 ModMul（内积）| 8×503 = 4024 次 × N=1024 | Barrett VV 路径 |
| 逐元素 ModMul（单项式）| 4×503 = 2012 次 × N=1024 | Barrett VV 路径 |
| **ModMul 合计** | **~6.2M 次** | 64-bit Barrett |
| SignedDigitDecompose | 503 次 × N=1024 × 4 digits | 有符号移位/减法 |

---

## 四、与 CKKS EvalRotate 的关键架构差异

| 维度 | CKKS EvalRotate | TFHE BlindRotate（STD128） |
|------|-----------------|--------------------------|
| 环维度 | 4096 | **1024**（更小） |
| 操作次数 | 1 次 keyswitch | **503 次** CMUX（串行） |
| NTT 总数 | ~20 | **~3018** |
| 多项式类型 | `DCRTPoly`（多 limb） | **`NativePoly`**（单 limb） |
| Get/SetElementAtIndex 拷贝 | **40% 开销**（最大瓶颈） | **无**（直接操作 NativePoly） |
| 主要标量内核 | SwitchCRTBasis | **SignedDigitDecompose**（新） |
| RVV 可覆盖率（估算） | ~55% | **~85%**（无接口拷贝开销） |

**关键优势**：TFHE 直接在 `NativePoly` 上操作，没有 `DCRTPoly::GetElementAtIndex` / `SetElementAtIndex` 的按值拷贝开销。我们在 CKKS 中发现的 40% 瓶颈在 TFHE 中完全不存在。

---

## 五、RVV 化可行性分析

### 5.1 可直接复用的已有工作

**重要发现**：TFHE 的热路径与 CKKS 共享相同的底层函数调用链。

| TFHE 操作 | 底层函数 | 是否已注入 RVV |
|-----------|---------|---------------|
| `NativePoly::SetFormat(EVALUATION)` | NTT forward transform | ✓ **已完成**（ntt-rvv.cpp） |
| `NativePoly::SetFormat(COEFFICIENT)` | NTT inverse transform | ✓ **已完成** |
| `NativePoly::operator*`（EVALUATION 域）| `m_values->ModMulEq` | ✓ **已完成**（Barrett VV） |
| `NativePoly::operator*=`（单项式）| 同上 | ✓ **已完成** |
| `NativePoly::operator+=` | ModAdd | ✓ **已完成**（modadd-rvv.c） |

**结论**：只要将 TFHE benchmark 链接到 `openfhe-install`（RVV 头文件版本），以上热路径自动获得 RVV 加速，无需任何新代码！

### 5.2 新需求：SignedDigitDecompose RVV

```cpp
// 当前标量代码（rgsw-acc.cpp 第 65-90 行）：
for (uint32_t k = 0; k < N; ++k) {
    auto r0 = (d0 << gBitsMaxBits) >> gBitsMaxBits;  // 有符号截断取低 gBits 位
    d0 = (d0 - r0) >> gBits;                          // 右移去掉已提取位
    if (r0 < 0) r0 += Q_int;                          // 非负化
    output[d][k] += r0;
}
```

RVV 化策略：
- `vsll + vsra`：有符号提取（gBitsMaxBits 位移）
- `vsub`：数字减法
- `vmslt + vmerge`：条件加 Q（替换 `if r0 < 0`）
- 4 次循环合并：对 digitsG2=4 轮同时处理

预期向量化效率：4-6×（主要是 shift + conditional add，无内存瓶颈）

贡献比例估算：N=1024 × digitsG2=4 × 503 次 ≈ **2.1M 标量操作**，
在 3018 NTT + 6.2M ModMul 背景下占比约 **10-15%**。

### 5.3 串行依赖分析（核心限制）

```
for i in [0..503):
    acc = AddToAccCGGI(acc, ek[i], a[i])
         ↑________________↓
         数据依赖：下一次读上一次写的 acc
```

503 次迭代完全串行，无法跨迭代并行。RVV 只能在每次迭代**内部**起作用：
- 每次 NTT(1024)：~8 个 butterfly 阶段，每阶段 512 个并发操作 → VLEN=512 下充分利用
- 每次 ModMul(1024)：1024/8 = 128 个 VLEN=512 向量操作

### 5.4 加速比估算

**标量基线估算**（STD128 单次 gate bootstrap）：
- NTT(1024)（标量）≈ 150K cycles（对比 NTT(4096) = ~300K，按 N·log(N) 缩放）
- 3018 × 150K = **453M cycles** for NTTs
- ModMul(1024)（标量）≈ 2K cycles/次（N=1024 × 2 cycles/mul）
- 6036 × 2K = **12M cycles** for ModMul
- SignedDigDecomp ≈ 5M cycles（纯标量）
- 总计 ≈ **~470M cycles** per gate bootstrap

**RVV 版本估算**：
- NTT(1024) RVV speedup ≈ 2×（与 N=4096 类似）→ 453M/2 = **226M cycles**
- ModMul RVV speedup ≈ 2.5×（Barrett VV）→ 12M/2.5 = **5M cycles**
- SignedDigDecomp RVV speedup ≈ 5× → 5M/5 = **1M cycles**
- 其余框架开销 ≈ 10M cycles（NativePoly 构造/析构，无 DCRTPoly 拷贝）
- 总计 ≈ **~242M cycles**

**预期端到端加速比：~1.9-2.2×**

和 CKKS EvalRotate(1.99×) 相近，但 TFHE 没有 DCRTPoly 拷贝开销，理论上 RVV 利用率更高。

---

## 六、gem5 实测结果（2026-05-30）

### 6.1 测试方法

由于 BTKeyGen 中的 Gaussian 噪声采样（Box-Muller 浮点运算）在 gem5 里极慢（估计 > 2 小时），
无法运行完整 gate bootstrap benchmark。改用 `bench_tfhe_core.cpp`：
绕过 BTKeyGen，直接对 TFHE 热路径内核（NTT + ModMul）在 TOY 参数规模（N=512）下单独测量。

操作次数等效 EvalBinGate(TOY) 的 64 次迭代：`N_NTTRUN=384`（64×6），`N_MULRUN=768`（64×12）。

### 6.2 实测数据

**TOY（N=512，Q=134,215,681）**

| 操作 | Scalar | RVV | 加速比 |
|------|--------|-----|--------|
| NTT(512) fwd+inv per pair | 6,698 cyc | 6,705 cyc | **1.00×** |
| ModMul(512) NTT 域 per op | 10,668 cyc | 3,016 cyc | **3.54×** |

**STD128（N=1024，Q=134,215,681，n=503）**

| 操作 | Scalar | RVV | 加速比 |
|------|--------|-----|--------|
| NTT(1024) fwd+inv per pair | 13,334 cyc | 13,321 cyc | **1.00×** |
| ModMul(1024) NTT 域 per op | 18,369 cyc | 5,500 cyc | **3.34×** |

### 6.3 NTT 在 N=512/1024 下加速比 1.0×——基线问题，非向量 NTT 失效

NTT(512) 和 NTT(1024) scalar 与 RVV 周期数几乎相同（误差 < 0.1%）。

**更正（2026-06-04）：早期把这归因为"strided store / index overhead 的架构级限制"是错误的。**
与 Rodrigues（TCHES 2025）的 standalone NTT 测试做交叉验证后，真正原因是**标量基线不同**：

| | scalar NTT(1024) fwd+inv | vector NTT(1024) fwd+inv | 加速比 |
|---|---|---|---|
| Rodrigues（手写朴素 CT NTT 基线）| 156,158 cyc | 13,745 cyc | 11.4× |
| 我们（OpenFHE 原生 NTT 基线）| 13,334 cyc | 13,321 cyc | 1.0× |

关键事实：
1. **我们的向量 NTT（13,321）≈ 他们的向量 NTT（13,745）**——向量化绝对性能持平，我们没有更慢。
2. **差距全在 scalar 基线**：OpenFHE 原生标量 NTT（纯标量、硬件 mulhu、ILP 极好，已反汇编确认无自动向量化）比手写朴素 CT NTT 快 11.7 倍。

因此他们 Table 2 的 7×~11× 是 (慢标量 → 向量)；我们的 1× 是 (快标量 → 向量)。分母差 11 倍，比值差 11 倍。

**N 越大向量化才拉开**：N=1024 时原生标量 NTT 已经很快，向量 KL 只能打平；N=4096+ 向量化逐元素吞吐优势超过标量循环 → ~2×。

端到端口径吻合：Rodrigues bootstrapping 1.94× ≈ 我们 EvalRotate 1.99×。

**自有对照组验证（2026-06-06，见 NTT_SCALAR_CONTROL.md）**：我们仿照 Rodrigues 在自己代码库里写了手写 scalar NTT 对照组（`ntt/bench_ntt_ref.cpp`，已确认未被自动向量化），实测：

| p | 手写 scalar NTT | 我们的向量 NTT | 加速比 |
|---|---|---|---|
| 1024 | 104,394 | 7,001 | **14.91×** |
| 4096 | 516,148 | 34,242 | 15.07× |
| 16384 | 2,329,928 | 316,496 | 7.36× |

我们的向量 NTT @ p=1024 = 7,001 cyc，对手写朴素标量加速 14.9×（达到/超过他们 9.03×）；对 OpenFHE 原生标量（6,667 cyc）则≈1×。**同一个向量 NTT，分母换成手写朴素标量就是 14.9×，换成 OpenFHE 优化标量就是 1×——证明向量实现健康，差异纯粹来自基线口径。**

NTT(1024) per-pair = 13,334 cyc ≈ 2 × NTT(512) per-pair（6,698 cyc），与理论 N·log(N) 线性缩放一致。

### 6.4 ModMul 加速稳定：3.54×（N=512）/ 3.34×（N=1024）

| N | Scalar per-op | RVV per-op | 加速比 |
|---|--------------|-----------|--------|
| 512 | 10,668 cyc | 3,016 cyc | 3.54× |
| 1024 | 18,369 cyc | 5,500 cyc | 3.34× |

ModMul 加速比在 N=512→1024 间略有下降（3.54→3.34×），整体稳定在 3.3-3.5×。
顺序访存结构使 RVV 的 8 路并行充分发挥，与 CKKS 中 Barrett VV 一致。

### 6.5 STD128 完整 gate bootstrap 实测外推

| 操作 | 次数 | Scalar | RVV |
|------|------|--------|-----|
| NTT(1024) fwd+inv | 6×503=3018 | 3018×13,334=**40.2M** | 3018×13,321=**40.2M**（1×）|
| ModMul(1024) | 12×503=6036 | 6036×18,369=**110.8M** | 6036×5,500=**33.2M**（3.34×）|
| SignedDigDecomp（估算）| 503 次 | ~5M | ~1M |
| **合计** | | **~156M cyc** | **~74M cyc** |
| **加速比** | | | **≈ 2.11×** |

**STD128 gate bootstrap 预期加速比：约 2.0-2.1×**

和 CKKS EvalRotate（1.99×）几乎相同——但成因完全不同：
- CKKS：NTT 2×，Barrett 2.5×，但 40% 是无法向量化的 DCRTPoly 拷贝
- TFHE：NTT 1×（太小），ModMul 3.34×，无接口拷贝开销

## 七、批量 NTT 设计与实现（2026-05-30）

### 7.1 根因分析

`ntt_korn_lambiote_vector` 使用 strided store（`vsse64`，stride=16）输出蝴蝶结果。
对于 N=512/1024，每个 Stage 只有 32/64 次向量迭代，strided store 的地址计算代价
与有效计算量相当，SIMD 收益被完全抵消。N=4096 有 256 次/Stage，足以摊销 → 2× 加速。

### 7.2 批量 NTT 方案

**数据布局**（interleaved）：`batch[j*8 + b] = poly_b[j]`

对 B=8 个多项式，同一 butterfly 位置 (k, k+m) 使用相同旋转因子 W（broadcast 标量）：
```
v_U  = vle64(batch + k*8)      ← unit-stride，加载 8 个多项式的 k 号系数
v_V  = vle64(batch + (k+m)*8)  ← unit-stride
v_WV = shoup_mul(v_V, W)        ← W 广播，Barrett 乘法
v_R0 = (v_U + v_WV) mod Q
v_R1 = (v_U - v_WV) mod Q
vse64(batch + k*8,     v_R0)   ← unit-stride store！（不是 vsse64）
vse64(batch + (k+m)*8, v_R1)   ← unit-stride store！
```

每次迭代处理 8 个独立蝴蝶，消除了 strided store 开销。

### 7.3 新增文件

| 文件 | 内容 |
|------|------|
| `ntt/batch_ntt_rvv.c`（新建） | `batch_ntt8_forward_rvv` / `batch_ntt8_inverse_rvv` |
| `ntt/ntt-rvv.h`（更新） | 新增 batch 函数声明，`g_ntt_root_table` 等全局指针声明 |
| `ntt/ntt-rvv.cpp`（更新） | 首次 NTT/INTT 调用时保存 twiddle table 指针 |
| `benchmark/bench_tfhe_batch_ntt.cpp`（新建） | 对比 sequential vs batch NTT，含 correctness 验证 |
| `benchmark/Makefile`（更新） | 新增 `run_rvv_batch_ntt` 目标 |
| `ntt/Makefile`（更新） | 新增 `bin/batch_ntt_rvv.o` 目标 |

### 7.4 实测结果（2026-05-30）

```
Sequential NTT (Korn-Lambiote, 377 reps × 2×8): per-NTT = 6,665 cyc
Batch    NTT (interleaved,     377 reps × 2×8): per-NTT = 5,645 cyc
Speedup: 1.18×
```

**只有 1.18×，远低于预期 2-4×。**

根本原因：对于大 m 阶段（m ≥ vl=8，尤其 m=512），批量 NTT 对每个 j 值单独 broadcast W（512 次），
而 Korn-Lambiote Stage C 每次 vle64 加载 8 个 W 值（64 次）。大 m 阶段的 W 加载开销
完全抵消了 unit-stride store 的收益。

| m 阶段 | Korn-Lambiote W 加载 | 批量 NTT W 加载 |
|--------|---------------------|----------------|
| m=1 | 1 次 broadcast | 1 次 broadcast（相同）|
| m=512 | 64 次 vle64（8 个 W/次）| 512 次 broadcast（1 个 W/次）|

**修复方向**：对大 m 阶段（m ≥ vl），改为在同一多项式内向量化 j 循环（一次加载 vl=8 个 W 值，
处理 vl 个不同的 butterfly position），而不是 vl 个多项式同一 position。这需要混合策略：

- m < vl：批量 B 个多项式，单个 W broadcast（当前实现，有效）
- m ≥ vl：向量化 j，处理 vl 个 butterfly positions，单个多项式（类似 Korn-Lambiote Stage C）

综合影响：批量处理对 TFHE gate bootstrap NTT 的实际收益约 1.2×，不改变总加速比估算（~2.0-2.1×）。

## 八、SignedDigitDecompose RVV 向量化（2026-06-02）

### 8.1 算法回顾

`SignedDigitDecompose` 是 `AddToAccCGGI` 的第二步（INTT 之后、数字 NTT 之前），
对 ct[0] 和 ct[1] 各 N=1024 个系数做有符号数字分解：

```
per coefficient k:
  d = center(t)                            ← t ∈ [0,Q) → d ∈ (-Q/2, Q/2]
  discard(d)                               ← 丢弃最高位（近似分解）
  for each of digitsG2/2=2 pairs:
    r0 = sign_extend(d0, gBits=9)
    d0 = (d0 - r0) >> 9  [算术右移]
    output[d+0][k] += (r0<0 ? r0+Q : r0)
    r1 = sign_extend(d1, gBits=9)
    d1 = (d1 - r1) >> 9
    output[d+1][k] += (r1<0 ? r1+Q : r1)
```

N=1024 系数完全独立 → 沿 N 维度向量化（vl=8）。
全程有符号算术：移位、条件加法，无模乘。

### 8.2 实测结果（2026-06-02，gem5 O3CPU，VLEN=512）

```
bench_signed_decomp: STD128, N=1024, digitsG2=4, REPS=1006

Scalar (1006 reps): per-call = 30,737 cyc
RVV    (1006 reps): per-call =  3,374 cyc
Speedup: 9.11×
Correctness: OK
```

**9.11× 远超预期 5×。** 移位+条件加法延迟低、ILP 高，流水线利用率优于 Barrett 乘法。

### 8.3 注入机制

`SignedDigitDecompose` 是 `RingGSWAccumulator` 的强符号（`T`）。
`AddToAccCGGI`（在 `.a` 内）对它的引用是 `U`（未定义），链接时解析：

```makefile
$(CXX) ... signed_decomp_rvv_override.o signed_decomp_rvv.o \
    -Wl,--start-group -lOPENFHEbinfhe_static ... -Wl,--end-group \
    -Wl,--allow-multiple-definition -o bench
```

我们的 `.o` 先于 `.a` 出现，链接器将 `rgsw-acc-cggi.o` 中的 `U` 引用解析为我们的版本。

### 8.4 完整热路径实测外推（含 SignedDigitDecompose）

| 操作 | 次数 | Scalar | RVV | 加速 |
|------|------|--------|-----|------|
| NTT/INTT(1024) | 3018 | 40.2M | 40.2M | 1.00× |
| ModMul(1024) | 6036 | 110.8M | 33.2M | 3.34× |
| **SignedDigitDecompose** | **1006** | **30.9M** | **3.4M** | **9.11×** |
| **合计** | | **181.9M** | **76.8M** | **2.37×** |

SignedDigitDecompose 向量化将 gate bootstrap 加速比从 **2.06× 提升到 2.37×**（+0.31×）。

### 8.5 新增文件

| 文件 | 内容 |
|------|------|
| `decomp/signed_decomp_rvv.c` | RVV 内核（raw uint64_t 数组） |
| `decomp/signed_decomp_rvv.h` | C 声明 |
| `decomp/signed_decomp_rvv_override.cpp` | C++ 注入层，覆盖 `RingGSWAccumulator::SignedDigitDecompose` |
| `decomp/SIGNED_DECOMP_RVV.md` | 详细技术文档 |
| `benchmark/bench_signed_decomp.cpp` | 独立 benchmark（scalar vs RVV，正确性验证）|

---

## 九、实现路径规划（更新）

### Phase 1：零额外代码的快速测试（1-2 天）

建立 `benchmark/bench_blindrotate.cpp`，分别链接：
- `openfhe-install-clang18`（纯标量）→ scalar 基线
- `openfhe-install`（RVV 头文件注入）→ 自动获得 Barrett+NTT 加速

预期结果：**约 1.7-1.9×**（仅靠现有注入，不含 SignedDigDecomp）

```cpp
// 关键测试点：
cc->GenerateBinFHEContext(STD128, GINX);
// ... KeyGen ...
cc->EvalBinGate(AND, EK, ct1, ct2);   // 触发完整 BlindRotate
```

### Phase 2：SignedDigitDecompose RVV（3-5 天）

新建 `binfhe/signed_decomp_rvv.c`，用 override.o 机制替换 `SignedDigitDecompose`（与 `switch_crt_basis_rvv` 同方法）。

预期额外增益：+0.1-0.2×（总加速比→约 2.0-2.2×）

### Phase 3（可选）：批量 BlindRotate

对 B 个 gate bootstrap 并发处理，将 B 个独立 acc 的 NTT 合并调度，利用向量寄存器间 pipeline：
- 实现难度：高（需重构 EvalAcc 接口）
- 吞吐提升：B=4 时约 1.3× 额外吞吐（overhead amortization）

---

## 八、依赖关系与风险

### 现有工作直接可用

| 需要 | 已有 | 状态 |
|------|------|------|
| Barrett VV（NTT 域逐元素乘） | `pmul/barrett_rvv.c` | ✓ 直接复用 |
| NTT forward/inverse（N=1024）| `ntt/ntt-rvv.cpp` | ✓ 同代码，需验证 N=1024 twiddle 正确性 |
| ModAdd/ModSub | `pmul/modadd_rvv.c` | ✓ 直接复用 |
| gem5 仿真环境 | 已建立 | ✓ 直接使用 |

### 需要验证/新建

| 项目 | 工作量 | 风险 |
|------|--------|------|
| NTT twiddle 表是否覆盖 N=1024 | 低（读代码确认） | 低 |
| bench_blindrotate.cpp harness | 中（2-3天） | 低 |
| SignedDigitDecompose RVV | 中（3-5天） | 低-中 |
| gem5 单次 gate bootstrap 运行时间 | 需估算 | 中 |

### 运行时间预警

单次 gate bootstrap ≈ 470M 标量 cycles，gem5 仿真速度约 200M cycles/min（经验值）：
- **每次 gem5 仿真约 2-3 分钟**（可接受，对比 MatVec 的数小时）

---

## 九、与研究计划的对应

研究计划（`research-plan-V0.1.md`）第 3.2 节预设：
- N=1024（✓ 正确）
- blnd rot 约占 60-70% 总时间（代码分析验证：EvalAcc 是 BootstrapGateCore 的绝对主体）
- batch 处理作为向量化主策略（✓ 有价值，但先做 Phase 1 验证单次 speedup 更重要）

**修正**：研究计划认为 "条件跳转（if v_i==1），分支密集" 是主要难点——这是早期文献对 TFHE 的描述（不预计算 NTT 版本）。OpenFHE 实现在 **NTT 域** 做 CMUX（Evaluation 格式），没有分支！热路径完全是：NTT + 逐元素 ModMul + 串行累加，没有 if/branch 问题。这使 RVV 化比预期容易。

---

## 十、结论（含全部实测数据，2026-06-02 最终更新）

### 各内核实测加速比

| 内核 | N | Scalar | RVV | 加速比 |
|------|---|--------|-----|--------|
| NTT(512) fwd+inv | 512 | 6,698 | 6,705 | 1.00× |
| NTT(1024) fwd+inv | 1024 | 13,334 | 13,321 | 1.00× |
| ModMul(512) | 512 | 10,668 | 3,016 | **3.54×** |
| ModMul(1024) | 1024 | 18,369 | 5,500 | **3.34×** |
| **SignedDigitDecompose** | **1024** | **30,737** | **3,374** | **9.11×** |

### STD128 gate bootstrap 完整热路径外推

| 操作 | 次数/bootstrap | Scalar | RVV | 加速 |
|------|--------------|--------|-----|------|
| NTT/INTT(1024) | 3018 | 40.2M | 40.2M | 1.00× |
| ModMul(1024) | 6036 | 110.8M | 33.2M | 3.34× |
| SignedDigitDecompose | 1006 | 30.9M | 3.4M | 9.11× |
| **合计** | | **181.9M** | **76.8M** | **2.37×** |

### 关键发现

1. **NTT(1024)：1.00×**——但这是基线问题，不是向量 NTT 失效。我们的向量 NTT（13,321 cyc/对）与 Rodrigues 修复 gem5 后的向量 NTT（13,745 cyc/对）持平；1.0× 源于我们的 scalar 基线是 OpenFHE 原生优化 NTT（比手写朴素 NTT 快 11.7×）。文献标称的 7×~27× 用的是慢标量基线。N=4096+ 时向量化才拉开到 ~2×。batch NTT（1.18×）和 j-vec DIT（0.60×）证明 Korn-Lambiote 已是此规模局部最优。

2. **ModMul(1024)：3.34×**。Barrett VV 向量化稳健，与 CKKS 共享同一注入路径。

3. **SignedDigitDecompose：9.11×**。纯移位+条件加法，超过 vl=8 的理论 8× 极限，流水线利用率高。通过 `--allow-multiple-definition` 链接注入，无需重编译 OpenFHE 库。

4. **整体加速比：2.37×**（外推）。成因与 CKKS EvalRotate(1.99×) 完全不同：NTT 无效但无接口拷贝开销；ModMul 和 SignedDecomp 高效向量化。

5. **主要限制**：503 次串行 CMUX 迭代有数据依赖，无法跨迭代并行；BTKeyGen Gaussian 采样在 gem5 里不可测，端到端 benchmark 无法运行。

---

## 附录：关键代码位置索引

| 功能 | 文件 | 行号 |
|------|------|------|
| gate bootstrap 入口 | `binfhe-base-scheme.cpp` | L76 `EvalBinGate` |
| BlindRotate 核心循环 | `binfhe-base-scheme.cpp` | L581 `EvalAcc` |
| CMUX 单次迭代 | `rgsw-acc-cggi.cpp` | L102 `AddToAccCGGI` |
| gadget 分解 | `rgsw-acc.cpp` | L54 `SignedDigitDecompose` |
| STD128 参数 | `binfhecontext.cpp` | L118 |
| 参数表列说明 | `binfhecontext.cpp` | L114（注释行）|
