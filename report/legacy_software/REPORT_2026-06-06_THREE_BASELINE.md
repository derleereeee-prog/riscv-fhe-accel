# 汇报稿：RVV 加速 OpenFHE——三口径加速比与基线严谨性

**日期：2026-06-06**
**平台：gem5 v24.1.0.2 O3CPU，RISC-V RVV（VLEN=512），OpenFHE 1.3.1（git HEAD）**
**可独立验证：见 VERIFICATION_GUIDE.md**

---

## 〇、执行摘要（30 秒）

在 RISC-V RVV 上向量化 OpenFHE 的 CKKS 与 TFHE 热路径，相对**纯标量软件**实现：
**NTT 16×、EvalMult 8.3×、EvalRotate 6.6×、CKKS MatVec 7.1×、TFHE gate bootstrap 7.70×**。

本阶段额外建立了**三口径基线验证体系**，并修复了一处早期 scalar 基线污染、厘清了
编译器自动向量化对加速比口径的影响——所有数字均可用 llvm-objdump + gem5 独立复现。

---

## 一、背景（1 分钟）

目标：在带 RVV 的低功耗 RISC-V 上加速边缘端同态加密的两类核心负载——
CKKS 密文矩阵向量乘（线性层）与 TFHE 门 bootstrapping（非线性激活）。

方法：通过头文件注入 / override.o / 链接注入，将 OpenFHE 热路径算子（NTT、Barrett 模乘、
CRT 基变换、Automorphism、ModAdd、SignedDecompose）替换为手写 RVV 实现，**不改 OpenFHE 算法**。
全部在 gem5 O3 模型上以 `rdcycle` 计时。

---

## 二、方法学核心：三种 scalar 基线（关键诚实点，2 分钟）

同一个 RVV 实现，对三种不同基线测加速比。**口径不同，数字差很多，必须讲清楚。**

| 基线 | 编译 | 含义 |
|------|------|------|
| **纯标量** | `-march=rv64gc`（ISA 无 V） | 完全无向量化——论文标准口径，"向量化总收益" |
| **自动向量化** | `-march=rv64gcv` 干净源码 | 编译器自动向量化简单循环——手写 RVV 的**边际收益**，最保守 |
| 手写对照组 | `-fno-vectorize` 手写朴素 kernel | kernel 级，对标 Rodrigues TCHES 2025 Table 2 |

三种基线均经 llvm-objdump 物理核验（纯标量库/二进制含 **0 条** RVV 指令）。

---

## 三、核心结果：完整三口径对比（3 分钟）

| 算子 | 纯标量(rv64gc) | 自动向量化(rv64gcv) | RVV | **RVV/纯标量** | RVV/自动向量化 |
|------|---------------|--------------------|-----|---------------|----------------|
| NTT(1024) 单次 | 109,780 | 47,001 | 6,678 | **16.4×** | 7.04× |
| NTT(4096) 单次 | 527,431 | 213,981 | 31,849 | **16.6×** | 6.72× |
| EvalAdd | 740,685 | 157,704 | 159,301 | **4.65×** | 1.0× |
| EvalMult(ct,pt) | 16,025,855 | 5,669,669 | 1,934,585 | **8.28×** | 2.93× |
| EvalRotate | 45,151,281 | 20,848,532 | 6,805,362 | **6.63×** | 3.06× |
| MatVec-64 端到端 | 1,575,693,536 | 620,043,488 | 220,713,354 | **7.14×** | 2.81× |
| TFHE gate bootstrap | 718,599,423 | 283,824,229 | 93,382,571 | **7.70×** | 3.04× |

> 全部为 gem5 **端到端实测**。TFHE 用 qemu 预生成 BTKey + 序列化、gem5 只计时一次
> EvalBinGate（完整门 bootstrap），取代了早期分量外推。RVV 列为同一套 openfhe-install。
>
> 注：TFHE 端到端（7.70× / 3.04×）低于早期外推（10.3× / 4.48×）——外推只计
> NTT+ModMul+SignedDecompose（最充分向量化部分），漏算了 LWE keyswitch / modswitch /
> sample extract（约 40% 运行时、向量化程度低）。端到端为诚实值。

---

## 四、严谨性亮点：基线污染排查 + 自动向量化澄清（3 分钟）

这是本阶段最能体现工作质量的部分，建议重点讲。

### 4.1 发现并修复 scalar 基线污染

单测 NTT 时出现"加速比 1×"的反常现象。三重证据定位根因：早期（layer1）的向量 NTT 注入
被**烘焙进了 scalar 基线库 `.a`**（`nm` 见 `U ntt_korn_lambiote_vector`），导致 scalar 与
RVV 两侧跑同一套向量 NTT。修复：用 git HEAD 干净源码重建 scalar 库（0 注入残留）。

### 4.2 厘清编译器自动向量化（EvalAdd 是铁证）

修复后 EvalAdd 仍显示 1×。llvm-objdump 证实：scalar 二进制有 7553 条编译器**自动生成**的
RVV 指令，但 0 条调用我们的代码——是 clang 对 ModAdd 平凡循环的自动向量化，**非污染**。
纯标量（rv64gc，禁 V）重测后 EvalAdd 回到 **4.65×**，彻底澄清。

### 4.3 结论

- 复杂算子（NTT 核心、Barrett 128位 Shoup）编译器啃不动 → 手写 RVV 价值真实且稳健
- 简单算子（ModAdd）编译器能自动向量化 → 手写边际收益小，但纯标量口径下仍有 4.65×
- 建立了三库 + llvm-objdump 审计的防复发体系

---

## 五、与文献对照（1 分钟）

| | NTT(1024) | 端到端 |
|---|---|---|
| Rodrigues TCHES 2025（gem5 1×512）| 9.03× | bootstrapping 1.94× |
| 本工作（纯标量口径）| 16.4× | TFHE 7.70× |
| 本工作（自动向量化口径）| 7.04× | EvalRotate 3.06× |

我们纯标量 NTT(16.4×)与自有手写对照组(14.9×)、纯标量 OpenFHE(16.4×)三者吻合，互证可信。
自动向量化口径的 EvalRotate(3.06×)与 Rodrigues 的 bootstrapping(1.94×)同量级（都含框架开销）。

---

## 六、汇报口径建议

- **主打**：纯标量口径（向量化总收益）——数字最强、论文标准、与文献可比
- **诚实补充**：自动向量化口径——"即便对手是会自动向量化的编译器，复杂算子仍有 2.8~7× 边际收益"，
  这是更难也更有说服力的论据
- **kernel 级**：手写对照组 7~15×，对标 Rodrigues Table 2

---

## 七、结论与后续

**结论**：CKKS/TFHE 热路径 RVV 化在纯标量口径下达到 NTT 16×、MatVec 7.1×、TFHE 7.70×；
建立了三口径可验证体系。

**后续**：① 接口拷贝瓶颈（EvalRotate 中 DCRTPoly Get/SetElementAtIndex）② VLEN=64/128 适配
③ 真实硬件验证。

---

## 八、可复现性

所有库、二进制、数字均可独立复现与核验，命令与预期结果见 **VERIFICATION_GUIDE.md**。
基线污染修复过程见 **REPORT_2026-06-06_BASELINE_FIX.md**。
