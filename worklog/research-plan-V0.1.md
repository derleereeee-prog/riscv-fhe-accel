# 研究计划：基于 RISC-V 向量扩展的边缘端同态加密加速研究

**版本：** 1.0
**起草日期：** 2026-03-31
**目标投稿：** DAC / CHES / IEEE Transactions on VLSI Systems

---

## 一、研究背景

### 1.1 隐私保护的边缘智能计算需求

随着隐私计算技术的成熟，数据上云但计算在密文上执行成为刚性需求。在边缘端部署全同态加密（FHE）的场景中，存在一个典型的矛盾：边缘设备的算力和功耗预算极其有限，无法承载 GPU 或 ASIC 加速器的部署成本；但边缘端又需要保护原始传感器数据的隐私——原始数据不能以明文形式离开设备。

这一矛盾在工业物联网场景尤为突出。以旋转机械故障诊断为例：边缘传感器每 10ms 采集一组三轴振动加速度和温度数据，形成 128 维时序向量；在边缘端完成特征提取后，上传的仅是 32 维压缩特征向量；云端对实时特征向量与故障特征向量库做内积匹配，输出故障预警。这条链路上，**密文的矩阵-向量乘法**和**密文内积**是核心计算负载。

类似的场景还包括：智能安防中人脸/行为特征向量的密文匹配、智慧农业中多维传感器向量的密文分类、可穿戴设备中心率/加速度向量的密文异常检测。在这些场景中，边缘端部署的硬件通常是被动散热或准被动散热的低功耗 MCU，不可能配备 GPU 或独立 ASIC。

### 1.2 同态加密的计算瓶颈

全同态加密的主要方案包括：

- **CKKS**（Conhey-Kim-Lauter-Stehle）：适合近似算术，广泛用于密文机器学习推理
- **BFV / BGV**：适合精确整数运算
- **TFHE**（Torus-based FHE / FHEW）：适合位操作和电路评估，programmable bootstrapping 支持任意非线性函数

在 DTCO 设定的边缘场景中，核心运算是 CKKS 方案的**密文矩阵-向量乘法**和**密文内积**。CKKS 的密文由两个多项式组成（c₀, c₁），多项式长度为 N（典型 N=2¹⁶=65536），每个系数在模数 q 上做算术运算。一次 CKKS 密文乘法的计算路径为：

```
输入：(c₀, c₁) × (d₀, d₁)
步骤1：NTT(c₀), NTT(c₁), NTT(d₀), NTT(d₁)        ← O(N log N)
步骤2：逐点乘法：NTT(c₀)×NTT(d₀), NTT(c₁)×NTT(d₁), ...
步骤3：INTT还原                                  ← O(N log N)
步骤4：Relinearization（密钥切换）               ← O(N log N)
步骤5：Scale management（缩放管理）
```

其中 **NTT（数论变换）** 占据总计算量的 70–80%，是天然的 RVV 向量化目标。Bootstrapping 用于重置密文噪声，支持任意深度计算，在边缘推理场景中决定了可执行的电路深度上限。

### 1.3 现有工作的不足

在 RISC-V + FHE 方向，Rodrigues 等人（TCHES 2025）率先实现了基于 RVV 的 CKKS 加速，在 CVA6 软核上实测 **NTT 操作 27× 加速**，端到端 CKKS 乘法（含 bootstrapping）达到 **1.94× 加速**。然而，该工作存在以下未解决的问题：

1. **TFHE 门 bootstrapping 的 RVV 化空白**：Rodrigues 覆盖了 CKKS/BFV/BGV，但未涉及 TFHE 方案，而 TFHE 在 programmable bootstrapping 场景（支持任意非线性函数）中有独特价值
2. **矩阵-向量乘法的端到端验证缺失**：现有工作以 kernel 评测为主（如单个 NTT），未在实际的密文矩阵-向量乘法场景下验证 RVV 加速效果
3. **方案切换（scheme switching）的 RVV 化未探索**：CKKS 与 TFHE 之间的 scheme switching 需要 RLWE ↔ LWE 密文转换，这一操作的 RVV 化从未被研究
4. **边缘低功耗场景的能效分析不足**： Rodrigues 在 CVA6 软核（高性能配置）上验证，缺乏面向超低功耗 MCU（RVV VLEN≤128bit）的适配性分析

### 1.4 研究动机

本研究计划针对上述不足，以 Rodrigues（2025）的方法论为基础，探索**基于 RISC-V RVV 扩展的边缘端同态加密加速**这一课题。核心动机是：

- 填补 TFHE 门 bootstrapping 的 RVV 化空白
- 在边缘低功耗约束下，系统评估 RVV 对密文矩阵-向量乘法的加速效果
- 为 RISC-V 生态提供首个面向边缘 FHE 场景的 RVV 优化开源代码库

---

## 二、研究目标

本研究的核心目标是：**在带有 RISC-V 向量扩展（RVV 1.0）的低功耗 RISC-V 处理器上，利用 RVV 向量化实现 CKKS 密文矩阵-向量乘法及 TFHE 门 bootstrapping 的高效加速，达到相对纯软件实现 2 倍以上的端到端加速比。**

具体分解为以下三个子目标：

1. **设计并实现基于 RVV 的 CKKS NTT/INTT 高效向量化库**，针对低 VLEN 配置（VLEN=64/128bit）优化，解决向量寄存器利用率不足的问题
2. **设计并实现 TFHE BlindRotate 的 RVV 化方案**，包括 LWE ↔ GLWE 密文转换的 RVV 优化
3. **在真实边缘硬件（RISC-V MCU）上完成端到端性能评测**，验证密文矩阵-向量乘法和内积计算的加速效果，并评估能效收益

---

## 三、研究内容

### 3.1 研究内容一：CKKS NTT/INTT 的 RVV 向量化（继承+扩展 Rodrigues）

#### 3.1.1 低 VLEN 配置下的 NTT 向量化策略

Rodrigues 在 VLEN=512/1024bit 的 CVA6 配置上验证了 RVV 对 NTT 的有效性，但玄铁 E907（VLEN=64/128bit）和 SiFive U25（VLEN=128/256bit）等低功耗 MCU 的向量长度远小于此值。当 VLEN 过小时，传统的 radix-2/4 NTT 的向量化因子受到严重限制，需要新的向量化策略。

**具体研究问题：**

- 当 VLEN=64bit 时，如何对 64-bit 系数的多项式（N=2¹⁶）进行分块，使得每个 butterfly 操作的中间结果不溢出向量寄存器容量？
- 如何利用 `vsetvli` 的动态向量长度调整，在不同 VLEN 的硬件上保持代码兼容性？
- 多项式分段（strip-mining）后的数据局部性是否对 cache 友好？

**预期产出：** 针对 VLEN=64/128/256/512 四档配置的 RVV-NTT 统一实现，适配玄铁 E907 和 SiFive U25 两种主流边缘 RISC-V MCU。

#### 3.1.2 密文矩阵-向量乘法的 RVV 实现

CKKS 密文矩阵-向量乘法（MatVec）的计算路径为：

```
输入：密文矩阵 M ∈ R²ₙᵏʰˡ（k 个多项式，h 个密钥槽）
      密文向量 v ∈ R²ₙ
步骤：对每列 c_i ∈ M：
      1. ENCODING：将 v_i 编码为明文多项式 p_i
      2. 密文乘法：c_mult = c ⊗ ENCODE(v_i)
      3. 累加：result += c_mult
      （其中 ⊗ 为 CKKS 密文乘法，含 NTT×NTT + INTT）
步骤：Bootstrap（如需要更深电路）
输出：结果密文
```

其中 **步骤 1-3 构成一个可并行的循环**，每列的处理完全独立，是 RVV 数据级并行的天然目标。

**具体研究问题：**

- 如何将多个 ENCODING 操作批量合并为一次 RVV 向量指令，减少标量指令开销？
- 密文乘法的中间结果复用（caching INTT 输出）能否通过 RVV register file 减少外部访存？
- 矩阵分块策略（blocking factor）如何选取，以在给定 VLEN 下最大化向量化利用率？

#### 3.1.3 密文内积的 RVV 实现

密文内积 ⟨v, w⟩ = Σ vᵢ · wᵢ 是本研究应用场景的核心操作。在 CKKS 方案中，内积运算等价于两次密文乘法和一次密文加法，其 RVV 加速路径为：

```
内积计算（2 个密文向量）：
  v = (v₀, v₁), w = (w₀, w₁)
  Step 1：c_prod = ENCODE(v) ⊗ ENCODE(w)  ← NTT×NTT + INTT
  Step 2：⟨v,w⟩ = CoeffToSlot(c_prod) + SumCoeffs(c_prod)
```

**关键观察**：Step 2 的 `SumCoeffs`（将多项式所有系数求和）是一个 **reduction 操作**，需要多条 RVV 指令组合（`vredsum.vs`），其效率取决于 RVV 的 reduction 单元性能。Rodrigues 未涉及这一操作。

#### 3.1.4 与 Rodrigues 方法论的差异化

Rodrigues 的工作是单多项式（one polynomial at a time）的 NTT/INTT 向量化，未涉及矩阵-向量乘法级别的 RVV 整合。本研究将在以下方面超出 Rodrigues 的贡献范围：

- 从单 kernel 评测到**端到端 MatVec 流程**的 RVV 化
- 从高性能 CVA6（VLEN=512+）到**超低功耗 MCU**（VLEN≤128）的 RVV 适配
- 从 NTT/INTT 到 **reduction / CoeffToSlot 等辅助操作**的 RVV 化

---

### 3.2 研究内容二：TFHE BlindRotate 的 RVV 化

#### 3.2.1 TFHE 门 bootstrapping 的计算结构

TFHE 的 gate bootstrapping 包含四个步骤：

```
输入：LWE 密文 (a, b) ∈ Tⁿ × T
Step 1（LWE-to-GLWE）：将 LWE 密文转换为 GLWE 密文（多项式形式）
Step 2（BlindRotate）：多项式旋转（核心开销，约 60-70% 总时间）
Step 3（SampleExtract）：从 GLWE 密文提取 LWE 密文
Step 4（LUT 线性组合）：根据 LUT 应用非线性函数
输出：更新后的 LWE 密文
```

BlindRotate 的核心操作为：

```
BlindRotate(P, v):
  for i in [0..n-1]:
    if v_i == 1: P = P · X^{a_i}  ← 多项式乘法 + 旋转
  return P
```

其中多项式乘法 P · X^{a_i} 可以通过 **预先计算的旋转多项式表** 转化为查表操作（table lookup），这是 TFHE 区别于 CKKS 的关键。

#### 3.2.2 RVV 对 TFHE BlindRotate 的适用性分析

TFHE BlindRotate 与 CKKS NTT 的关键差异决定了 RVV 化的难度：

| 特性 | CKKS NTT | TFHE BlindRotate |
|------|---------|------------------|
| 多项式长度 N | 2¹⁶=65536（大） | 2¹⁰=1024（小） |
| 向量操作 | 蝶形单元，易向量化 | 旋转表查找，难向量化 |
| 数据访问模式 | 顺序，可预测 | 条件跳转（if v_i==1），分支密集 |
| 主要开销 | NTT（O(N log N)） | BlindRotate（表查找密集） |

**核心问题**：当 N=1024 时，每个多项式系数数量有限，RVV 的向量通道并行优势难以发挥。

**解决思路**：将 **N 个独立的 BlindRotate 操作批量并行**（batch processing），利用 SIMD 同时处理 N 个密文的 gate bootstrapping，从而充分利用 RVV 的向量通道。

```
批量 BlindRotate（batch_size = B）：
  for j in [0..B-1]:
    v_j = LWE密文[j] 的旋转向量
    P_j = GLWE密文[j] 的明文多项式
  → 向量化：同时对 B 个 (P_j, v_j) 执行 BlindRotate
```

#### 3.2.3 LWE ↔ GLWE 密文转换的 RVV 化

LWE 到 GLWE 的转换涉及 **矩阵-向量乘法**（LWE 的 (a, b) 中的 a 是 n 维向量，与密钥 s 做点积），这与本研究的核心应用（矩阵-向量乘法）完全一致，可以复用 3.1.2 的 RVV 实现。

**具体研究问题：**

- LWE-to-GLWE 转换（LWE 密文的 n 维向量与密钥 s 的点积）在 RVV 上的向量化是否与 CKKS MatVec 共享同一套数据布局策略？
- GLWE-to-LWE（SampleExtract）在 RVV 上的实现是否可行？

---

### 3.3 研究内容三：方案切换（Scheme Switching）的 RVV 化探索

#### 3.3.1 CKKS ↔ TFHE 切换的应用场景

在隐私保护的神经网络推理场景中，**CKKS** 常用于矩阵乘法层（线性运算），**TFHE** 常用于激活函数层（非线性运算，需要 programmable bootstrapping）。两种方案之间的 scheme switching 需要 RLWE ↔ LWE 密文转换。

典型的应用路径：

```
CKKS 层（密文矩阵乘法）→ Scheme Switching → TFHE 层（激活函数 via programmable bootstrapping）→ Scheme Switching → CKKS 层
```

#### 3.3.2 RVV 对 Scheme Switching 的加速潜力

Scheme Switching 的计算路径涉及：

```
CKKS-to-TFHE：
  1. CKKS Decrypt → 明文多项式 P
  2. Modulus Down → 将 P 缩放至 TFHE 安全参数范围
  3. Encode → 编码为 TFHE 明文
  4. TFHE Encrypt → 生成 GLWE 密文
```

步骤 1、2、4 均涉及多项式操作，是 RVV 的潜在目标。步骤 2 的缩放操作是标量密集，可以通过 RVV 的向量-标量混合指令处理。

**研究价值**：目前没有任何工作研究 scheme switching 的 RVV 加速，这是本研究的潜在附加贡献（如果时间允许）。

---

## 四、研究方法

### 4.1 总体技术路线

本研究遵循"**算法分析 → 向量化策略设计 → 实现 → 评测**"的闭环方法论：

```
Step 1: Profiling（基线建立）
  → 在玄铁 E907 和 SiFive U25 上，用纯软件（gcc -O3）建立 CKKS MatVec 和 TFHE BlindRotate 的性能基线

Step 2: 瓶颈分析（热点识别）
  → 识别各操作的 cycle breakdown（NTT / INTT / MatMult / Bootstrapping 各占多少比例）

Step 3: RVV 向量化设计与实现
  → 根据热点分析结果，优先对占比最高的 kernel 做 RVV 化
  → 使用 RISC-V 工具链（riscv64-unknown-elf-gcc + p/rvv intrinsic）实现

Step 4: RTL 仿真验证（如条件允许）
  → 在 FireSim 或 QEMU RVV 模拟器上验证 RTL 行为正确性

Step 5: 性能评测
  → 在真实硬件（玄铁 E907 / SiFive U25）上完成端到端评测
  → 采集：cycle count、latency (ms)、speedup ratio、throughput (ops/sec)

Step 6: 能效分析
  → 测量 power（mW）× latency（ms）= energy（mJ）
  → 对比 RVV 加速版 vs. 纯软件版的能效改善比
```

### 4.2 软硬件实验平台

#### 4.2.1 硬件平台（三档配置，覆盖高/中/低）

| 平台 | CPU | VLEN | 频率 | 典型功耗 | 说明 |
|------|-----|------|------|---------|------|
| 高性能基线 | CVA6（软核，FPGA） | 512-bit | 50MHz（FPGA） | ~500mW | Rodrigues 基准参考 |
| 中档验证 | SiFive U25（FPGA SoC） | 128-bit | 100MHz（FPGA） | ~100mW | 平衡性能与功耗 |
| 低功耗目标 | 玄铁 E907（MCU） | 64-bit | 400MHz | ~50mW | **本研究主要目标硬件** |

#### 4.2.2 软件栈

| 组件 | 选择 | 说明 |
|------|------|------|
| FHE 库 | OpenFHE（开源，支持 CKKS+TFHE） | Rodrigues 同样使用，便于对比 |
| RVV Intrinsic 库 | `riscv_vector.h` | 标准 RVV intrinsics，跨编译器兼容 |
| 编译器 | gcc 13+ / clang 16+（带 -march=rv64gcv） | 支持 RVV 1.0 |
| 仿真器 | QEMU（riscv64, RVV 支持） | RTL 不可用时的备选验证 |
| RTL 仿真 | Verilator（open-source） | 真实 cycle-accurate 验证 |

#### 4.2.3 测试向量与基准程序

| 基准程序 | 参数配置 | 说明 |
|---------|---------|------|
| **CKKS MatVec-32** | N=2¹⁴, logP=440, logQ=218, 32 维向量 | 本研究核心应用场景 |
| **CKKS MatVec-128** | N=2¹⁴, 128 维向量 | 更大规模验证 |
| **CKKS InnerProduct-32** | N=2¹⁴, 32 维向量内积 | 内积操作专项测试 |
| **CKKS Bootstrapping** | N=2¹⁴, 深度=1 | Bootstrapping 单独评测 |
| **TFHE GateBootstrap** | N=2¹⁰, l=2, Bg=2⁸ | TFHE BlindRotate 单独评测 |
| **TFHE LUT-apply** | N=2¹⁰, 4-bit LUT | 可编程 bootstrapping 测试 |

---

## 五、实验设计

### 5.1 实验一：CKKS NTT/INTT RVV 加速基准（单 kernel 级）

#### 实验目的

验证 RVV 对 CKKS NTT 和 INTT 的加速效果，建立单 kernel 的 speedup 基线，为端到端 MatVec 提供性能参照。

#### 实验步骤

1. **基线建立**：在玄铁 E907（gcc -O3，无 RVV，无 intrinsics）上实现标准 radix-2 Cooley-Tukey NTT，记录 1000 次迭代的平均 cycle count
2. **RVV 向量化实现**：使用 `riscv_vector.h` 实现分块 radix-2 NTT（strip-mining = VLEN/64），记录相同迭代次数下的平均 cycle count
3. **参数扫描**：对 VLEN ∈ {64, 128, 256, 512} 和 N ∈ {2¹², 2¹³, 2¹⁴, 2¹⁵} 的所有组合，分别测量基线和 RVV 版本的 cycle count

#### 采集数据

| 数据项 | 测量方式 | 单位 |
|--------|---------|------|
| Cycle count（NTT 前向变换） | `rdcycle` 指令，1000 次平均 | cycles |
| Cycle count（INTT 逆向变换） | 同上 | cycles |
| Speedup ratio | RVV 版本 / 基线版本 | 倍数 |
| 向量利用率 | 实际使用向量通道 / 总向量通道 | % |
| 编译后二进制大小 | `size` 工具 | bytes |

#### 预期结果

- VLEN=512 下 speedup 应接近 Rodrigues 的 ~27×
- VLEN=64 下 speedup 应显著降低（预期 3–8×），具体数值反映向量长度对 NTT RVV 化的影响曲线

#### 论文对应图

- **图1（提议）**：不同 VLEN 下 NTT speedup 柱状图，x 轴为 VLEN，y 轴为 speedup ratio，标注 N=2¹⁴ 的曲线
- **图2（提议）**：cycle breakdown 饼图，显示 NTT/INTT/其他在 MatVec 总时间中的占比

---

### 5.2 实验二：密文矩阵-向量乘法端到端评测

#### 实验目的

验证 RVV 化 CKKS MatVec 在本研究设定的工业物联网场景（32 维特征向量）下的端到端加速效果，是本研究的核心实验。

#### 实验步骤

1. **基线**：在玄铁 E907 上，用 OpenFHE 纯软件实现 CKKS MatVec-32，测量端到端 latency（含编码+密文乘+累加，不含 bootstrapping）
2. **RVV 加速版**：在玄铁 E907 上，使用 RVV intrinsic 重写 MatVec 中的所有 NTT 操作，测量相同输入下的端到端 latency
3. **方案对比**：在 SiFive U25（VLEN=128）上重复相同实验，对比 VLEN 变化对端到端 speedup 的影响
4. **规模扫描**：对向量维度 32/64/128/256 逐一测量，记录 RVV 加速版和基线版的 latency

#### 采集数据

| 数据项 | 测量方式 | 单位 |
|--------|---------|------|
| MatVec-32 latency（基线） | `rdcycle`，100 次平均 | ms |
| MatVec-32 latency（RVV） | 同上 | ms |
| Speedup ratio | 基线 / RVV | 倍数 |
| Throughput（ops/sec） | 1000ms / latency | ops/sec |
| 功耗（可选） | 示波器 + 电流探头 | mW |
| 能效比 | speedup / power_ratio | 相对值 |

#### 关键测量点

- **核心指标**：MatVec-32 端到端 speedup ≥ 2×
- **次要指标**：MatVec-128 端到端 speedup（验证规模化场景下的 RVV 收益）
- **边界条件**：VLEN=64 时 speedup 是否仍 ≥ 2×（最低目标硬件）

#### 论文对应图

- **图3（核心）**：MatVec-32 端到端 latency 对比（基线 vs. RVV），按 VLEN 分组
- **图4（核心）**：Speedup vs. 向量维度（32/64/128/256），对比 VLEN=64 和 VLEN=128

---

### 5.3 实验三：TFHE BlindRotate RVV 化评测

#### 实验目的

评估 RVV 对 TFHE BlindRotate 的加速潜力（batch 处理模式），确定 TFHE 是否值得在 RISC-V 生态中做 RVV 化投入。

#### 实验步骤

1. **基线**：在玄铁 E907 上，用 OpenFHE-TFHE 纯软件实现 1000 次 BlindRotate，记录总 cycle count
2. **批量 BlindRotate RVV 化**：将 B 个 BlindRotate 操作合并为一次 RVV 向量化循环，测量 B ∈ {4, 8, 16, 32} 下的 speedup
3. **LWE-to-GLWE RVV 化**：复用实验一的 NTT RVV 实现，测量 LWE → GLWE 转换的加速比

#### 采集数据

| 数据项 | 测量方式 | 单位 |
|--------|---------|------|
| BlindRotate latency（B=1，基线） | `rdcycle`，1000 次平均 | ms |
| BlindRotate latency（B=8，RVV） | 同上 | ms |
| Batch speedup ratio | B=1 基线 / B=8 RVV | 倍数 |
| Batch-B speedup 曲线 | B ∈ {4,8,16,32} | 倍数 |
| LWE-to-GLWE speedup | 复用实验一 NTT 数据 | 倍数 |

#### 关键测量点

- B=8 时 BlindRotate speedup 预期：2–5×（低于 NTT 的 27×，因为 BlindRotate 有大量不可向量化的分支和控制流）
- 如果 B=8 时 speedup < 1.5×，说明 TFHE BlindRotate 不适合 RVV 化，应作为本研究的一个明确结论（negative result 也有发表价值）

#### 论文对应图

- **图5**：Batch BlindRotate speedup vs. batch size（B），标注各 B 值下的 speedup 和向量利用率

---

### 5.4 实验四：能效综合评测

#### 实验目的

验证 RVV 加速在低功耗约束下的能效优势，证明"用 RVV 而非 GPU/ASIC"这一选择的合理性。

#### 实验步骤

1. **功耗测量**：在玄铁 E907 上，用示波器 + 电流探头测量基线版本和 RVV 版本运行 MatVec-32 时的实时电流波形
2. **能效计算**：Energy = Power（平均）× Latency；对比基线和 RVV 版本的能效比
3. **对比参照**：在同一芯片上，对比 RVV FHE 加速方案与模拟的 GPU/ASIC 部署能效（引用文献数据）

#### 采集数据

| 数据项 | 测量方式 | 单位 |
|--------|---------|------|
| 峰值功率 | 示波器最大值 | mW |
| 平均功率 | 示波器积分/时间 | mW |
| MatVec-32 Energy（基线） | Power_avg × Latency | mJ |
| MatVec-32 Energy（RVV） | 同上 | mJ |
| 能效改善比 | Energy_baseline / Energy_RVV | 倍数 |

#### 论文对应图

- **图6**：能效对比柱状图（基线 vs. RVV vs. 引用 ASIC 数据）

---

### 5.5 实验五：应用层验证（端到端场景测试）

#### 实验目的

在完整的应用链路（传感器数据采集 → 特征提取 → 密文化 → 云端内积匹配）上验证 RVV FHE 加速的实际收益，证明研究的应用价值。

#### 实验步骤

1. **建立故障特征库**：模拟 10 种工业旋转机械故障模式，生成对应的 32 维特征向量集合（k=10）
2. **边缘推理**：模拟边缘传感器（x/y/z 振动 + 温度），经过 RVV 加速的特征提取流程，生成 32 维特征向量
3. **密文化与上传**：将 32 维特征向量编码为 CKKS 密文
4. **云端内积匹配（模拟）**：在边缘本地模拟云端内积匹配，计算 32 维实时向量与故障库的 10 个内积值
5. **决策延迟测量**：从传感器数据输入到内积结果输出的完整链路延迟

#### 采集数据

| 数据项 | 测量方式 | 单位 |
|--------|---------|------|
| 特征提取延迟（基线） | `rdcycle` | ms |
| 特征提取延迟（RVV） | 同上 | ms |
| 密文化延迟 | 同上 | ms |
| 单次内积延迟（基线/RVV） | 同上 | ms |
| 端到端推理延迟 | 同上 | ms |
| Speedup ratio（端到端） | 基线 / RVV | 倍数 |

#### 论文对应图

- **图7**：端到端推理 pipeline 示意图（应用层验证）
- **图8**：各阶段延迟 breakdown（基线 vs. RVV，分段柱状图）

---

## 六、可行性分析

### 6.1 技术可行性

**已有基础：** Rodrigues（TCHES 2025）已证明 RVV 对 CKKS NTT 的有效性（27×），OpenFHE 库已支持 CKKS+TFTE，本研究的 RVV intrinsic 实现可直接基于其方法论，无须从零出发。

**技术风险 1（低风险）：** 低 VLEN（64/128bit）配置下的 NTT 向量化效率可能低于 Rodrigues 的高性能配置，**应对策略**：采用 strip-mining + loop unrolling 组合优化，实验一的结果将给出量化评估。

**技术风险 2（中风险）：** TFHE BlindRotate 的 RVV 化（实验三）存在不确定性——RVV 对分支密集的控制流效率不高，可能导致低 speedup。**应对策略**：优先实现可向量化的 LWE-to-GLWE 转换（实验三的一部分），BlindRotate 作为探索性目标，negative result 同样有发表价值。

**技术风险 3（低风险）：** 真实硬件（玄铁 E907）的 RVV 实现可能与模拟器不完全一致。**应对策略**：同时在 QEMU（支持 RVV）和真实 FPGA/芯片上验证，交叉确认。

### 6.2 资源可行性

| 资源 | 需求 | 可获得性 |
|------|------|---------|
| RISC-V 编译器 | gcc 13+ / clang 16+，支持 -march=rv64gcv | 公开可得 |
| 玄铁 E907 | RISC-V MCU，VLEN=64，400MHz | 阿里平头哥，玄铁 E907 已开放 |
| SiFive U25 | RISC-V SoC，VLEN=128 | SiFive FPGA 开发板可获取 |
| OpenFHE 库 | 开源，支持 CKKS+TFHE | github.com/openfheorg/openfhe-development |
| RVV 模拟器 | QEMU RVV 支持 | 公开可得 |
| 功耗测量设备 | 示波器 + 电流探头 | 实验室已有 |

### 6.3 时间可行性

| 阶段 | 任务 | 建议周期 |
|------|------|---------|
| Phase 1 | 文献调研 + 复现 Rodrigues 基线 | 第 1–2 个月 |
| Phase 2 | RVV-NTT 实现（实验一）| 第 3–4 个月 |
| Phase 3 | MatVec 端到端实现与评测（实验二） | 第 5–6 个月 |
| Phase 4 | TFHE BlindRotate 探索（实验三） | 第 7–8 个月 |
| Phase 5 | 能效与应用验证（实验四/五）| 第 9–10 个月 |
| Phase 6 | 论文撰写 | 第 11–12 个月 |

---

## 七、预期结果

### 7.1 主要预期结果

| 预期结果 | 目标指标 | 置信度 |
|---------|---------|--------|
| CKKS NTT RVV 加速（VLEN=64） | Speedup ≥ 5× | 高 |
| CKKS NTT RVV 加速（VLEN=512）| Speedup ≥ 20× | 高 |
| MatVec-32 端到端加速 | **Speedup ≥ 2×**（核心指标）| 高 |
| TFHE BlindRotate 批量 RVV（B=8）| Speedup ≥ 1.5×（探索性）| 中 |
| LWE-to-GLWE 转换加速 | Speedup ≥ 3×（复用 NTT）| 高 |
| 能效改善 | Energy reduction ≥ 1.5× | 高 |

### 7.2 预期论文产出

**目标 A（首选）：IEEE Transactions on VLSI Systems**

- 预期题目：*RVV-Based Acceleration of CKKS Matrix-Vector Multiplication on Low-Power RISC-V MCUs*
- 匹配度：VLSI 期刊重视系统级贡献和实验数据的完整性，MatVec 端到端评测 + 能效分析完全符合要求
- 创新点：首个面向低功耗 RISC-V MCU 的 CKKS MatVec RVV 加速方案，含 TFHE BlindRotate 探索性评测

**目标 B（备选）：ACM/IEEE DAC**

- 预期题目：*Accelerating Homomorphic Encryption on Edge RISC-V Processors with Vector Extensions*
- 匹配度：DAC 重视系统实现和实际测量数据，实验设计（五组实验）完整对应 DAC 的演示要求
- 截稿时间：DAC 截稿通常在 11 月，需要提前规划

**目标 C（备选）：IACR CHES**

- 预期题目：*RVV for TFHE: Opportunities and Limits of Vector Extensions for Torus-based FHE*
- 匹配度：CHES 的密码学硬件社区对 FHE 加速和 RISC-V 均有强烈兴趣，TFHE BlindRotate RVV 化（即使结果是 negative）有明确的话题性
- 创新点：首个系统性评估 RVV 对 TFHE 适用性的工作，含 negative result 的诚实讨论

### 7.3 预期软件产出

- 开源 RISC-V RVV FHE 库（Apache 2.0 或 MIT license）
- 包含：RVV-NTT / RVV-INTT / RVV-MatVec / 实验评测脚本
- 目标 repo：GitHub，与 OpenFHE 官方联动

### 7.4 与 Rodrigues（2025）的差异化定位

| 维度 | Rodrigues | 本研究 |
|------|---------|--------|
| 目标硬件 | CVA6（VLEN=512+） | 玄铁 E907（VLEN=64）+ SiFive U25 |
| 核心贡献 | NTT/INTT kernel 加速 | 端到端 MatVec + TFHE 探索 |
| 方案覆盖 | CKKS/BFV/BGV | CKKS（核心）+ TFHE（探索） |
| 应用验证 | NN 推理 | 工业 IoT 故障诊断 |
| Speedup 目标 | NTT 27× | MatVec 端到端 ≥ 2× |
| 硬件功耗 | ~500mW（FPGA） | 50mW（MCU） |

---

## 八、总结

本研究以 Rodrigues（TCHES 2025）的方法论为基础，探索**基于 RISC-V RVV 的边缘端同态加密加速**这一课题。核心贡献是首个面向低功耗 RISC-V MCU（玄铁 E907，VLEN=64）的 CKKS 密文矩阵-向量乘法 RVV 加速方案，同时对 TFHE BlindRotate 的 RVV 化潜力做系统性评估。

