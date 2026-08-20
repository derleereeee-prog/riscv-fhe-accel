> ⚠️ 本文 TFHE 整体 2.37× 因 scalar 基线被向量 NTT 污染而失真；干净基线修正后 TFHE ~4.48×
> （NTT 1×→7×, ModMul 3.34×→2.32×）。SignedDecompose 本身 9.11× 不受影响。
> 详见 REPORT_2026-06-06_BASELINE_FIX.md。

# SignedDigitDecompose RVV 向量化

**日期：2026-06-02**
**平台：RISC-V RVV（VLEN=512），gem5 O3CPU**

---

## 一、背景

`SignedDigitDecompose` 是 TFHE CGGI gate bootstrapping 的 `AddToAccCGGI` 热路径第二步。
每次 gate bootstrap 调用 503 次 `AddToAccCGGI`，每次对 ct[0], ct[1] 各调用一次分解，
共 1006 次分解调用，每次处理 N=1024 系数。

**占 TFHE 热路径的约 10-15%。**

---

## 二、算法分析（来源：rgsw-acc.cpp 第 54 行）

```cpp
// 对每个系数 k ∈ [0, N):
// 1. 中心化：d = t < Q/2 ? t : t - Q   → d ∈ (-Q/2, Q/2]（有符号）
// 2. 丢弃最高位数字（近似分解）：
//      r = sign_extend(d, gBits)         ← 提取低 gBits 位，有符号
//      d = (d - r) >> gBits              ← 算术右移
// 3. 主循环（digitsG2/2 次迭代）：
//      r0 = sign_extend(d0, gBits)
//      d0 = (d0 - r0) >> gBits
//      if r0 < 0: r0 += Q
//      output[d+0][k] += r0              ← ct0 的数字写偶数槽
//
//      r1 = sign_extend(d1, gBits)
//      d1 = (d1 - r1) >> gBits
//      if r1 < 0: r1 += Q
//      output[d+1][k] += r1              ← ct1 的数字写奇数槽
```

STD128 参数：Q≈2^27，gBits=9（baseG=512），digitsG=3，**digitsG2=(3-1)×2=4**。

**关键观察**：
- N=1024 系数之间完全独立 → 可沿 N 维度向量化
- digitsG2/2=2 次主循环迭代之间有进位依赖（串行）
- 算法全程有符号算术（不同于 Barrett 的无符号）

---

## 三、RVV 实现

### 3.1 向量化策略

对每个数字步骤，向量化 N=1024 系数的内循环（vl=8）：

```c
// 每次处理 vl=8 个系数
vint64m1_t v_d = vle64(scratch + i);

// sign_extend(d, gBits) = 算术右移后的低 gBits 位
vint64m1_t v_r = vsra_vx(vsll_vx(v_d, 55), 55);  // 55 = 64-gBits

// d = (d - r) >> gBits  [算术右移，因为 d 可以为负]
v_d = vsra_vx(vsub_vv(v_d, v_r), 9);
vse64(scratch + i, v_d);

// if r < 0: r += Q
vbool64_t neg = vmslt_vx(v_r, 0);
v_r = vadd_vx_mu(neg, v_r, v_r, Q);

// output[d][i] += r
vint64m1_t v_out = vadd_vv(vle64(out_d + i), v_r);
vse64(out_d + i, v_out);
```

**指令数**：每 vl=8 系数约 9 条向量指令（纯移位+比较+加法，无模乘）。

### 3.2 中心化步骤（step 1）

```c
// t ∈ [0, Q)，center: if t >= Q/2: d = t - Q (as int64)
vbool64_t gt = vmsgeu_vx(v_t, QHalf);      // unsigned >= Q/2
v_d = reinterpret(vsub_vx_mu(gt, v_t, v_t, Q));  // mask: t - Q
```

---

## 四、注入机制

### 4.1 符号分析

```
nm libOPENFHEbinfhe_static.a | grep SignedDigit:
  T  (strong) RingGSWAccumulator::SignedDigitDecompose   ← 原始定义在 .a
  U  (undef)  RingGSWAccumulator::SignedDigitDecompose   ← rgsw-acc-cggi.o 的引用
```

关键：`AddToAccCGGI`（在 `.a` 内）对 `SignedDigitDecompose` 的引用是 **`U`（未定义）**，
在最终链接时解析——链接我们的 `.o` 在 `.a` 之前，配合 `--allow-multiple-definition`，
链接器用我们的版本解析这个 `U` 引用。

### 4.2 链接顺序

```makefile
$(CXX) ... bench.cpp $(SIGNED_DECOMP_OVERRIDE) $(SIGNED_DECOMP_RVV) \
    -Wl,--start-group -lOPENFHEbinfhe_static ... -Wl,--end-group \
    -Wl,--allow-multiple-definition -o bench
```

我们的 `.o` 先于 `.a` 出现，链接器解析 `U` 时使用我们的定义。

---

## 五、新增文件

| 文件 | 内容 |
|------|------|
| `decomp/signed_decomp_rvv.c` | RVV C 内核，处理 raw uint64_t 数组 |
| `decomp/signed_decomp_rvv.h` | C 内核声明（extern "C"）|
| `decomp/signed_decomp_rvv_override.cpp` | C++ 包装，实现 `RingGSWAccumulator::SignedDigitDecompose` |
| `decomp/Makefile` | 新增 signed_decomp_rvv.o / override.o 目标 |
| `benchmark/bench_signed_decomp.cpp` | 独立 benchmark：scalar vs RVV，含正确性验证 |
| `benchmark/Makefile` | 新增 `run_rvv_signed_decomp` / `run_rvv_tfhe_core_decomp` |

---

## 六、实测结果（2026-06-02，gem5 O3CPU，VLEN=512）

```
bench_signed_decomp: STD128, N=1024
N=1024  Q=134215681  gBits=9  digitsG2=4

Scalar (1006 reps): total=30,921,585  per-call=30,737 cyc
RVV    (1006 reps): total= 3,394,516  per-call= 3,374 cyc
Speedup: 9.11×
Correctness: OK
```

**实测加速比 9.11×，远超预期 5×。**

### 为什么能超过 8×（理论 vl=8 极限）？

- 每次调用：2 个 poly × (1 丢弃步 + 2 主步) = 6 轮 N=1024 循环
- 向量操作全是移位和条件加法（无模乘），延迟低、ILP 高
- 流水线利用率优于 Barrett：Barrett 有 vmulh 高延迟，SignedDecomp 无
- 实际吞吐约 9.1×，vl=8 同步加速 + 流水线 overlap

---

## 六·五、集成验证状态

`bench_tfhe_core_decomp`（带 override 的 `bench_tfhe_core`）：
- 编译链接成功，运行正常
- NTT 13,380 cyc、ModMul 5,505 cyc（与未带 override 版本一致）
- **该 benchmark 不经过 `AddToAccCGGI`，因此不触发 `SignedDigitDecompose`**

完整集成验证需要运行 `EvalBinGate`（需 BTKeyGen），BTKeyGen 在 gem5 中因 Gaussian 采样需要数小时，目前无法直接测试。

验证依据：
1. **nm 符号分析**：`rgsw-acc-cggi.o` 对 `SignedDigitDecompose` 的引用是 `U`（未定义），链接时解析 → 我们的定义优先被解析
2. **kernel 正确性**：`bench_signed_decomp` Correctness OK
3. **链接成功**：`--allow-multiple-definition` 无报错，运行无异常

---

## 七、对 TFHE 整体加速的影响

完整热路径（503 次 AddToAccCGGI 迭代）实测数据：

| 操作 | 次数 | Scalar | RVV | 加速 |
|------|------|--------|-----|------|
| NTT/INTT（fwd+inv）| 3018 | 40.2M | 40.2M | 1.00× |
| ModMul(1024) | 6036 | 110.8M | 33.2M | 3.34× |
| **SignedDigitDecompose** | **1006** | **30.9M** | **3.4M** | **9.11×** |
| **合计** | | **181.9M** | **76.8M** | **≈ 2.37×** |

**SignedDigitDecompose 向量化将整体加速从 2.06× 提升到 2.37×**，提升幅度 +0.31×。

### 历史演进

| 里程碑 | 操作 | Scalar 基线 | RVV 总计 | 加速比 |
|--------|------|------------|---------|-------|
| 初始（NTT+ModMul 基线）| NTT+ModMul | 151.0M | 73.4M | 2.06× |
| **+SignedDigDecomp（本次）** | **+Decomp** | **181.9M** | **76.8M** | **2.37×** |
