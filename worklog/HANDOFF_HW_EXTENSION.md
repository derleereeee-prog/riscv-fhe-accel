# 转交 Prompt：从 RVV 软件加速 → 轻量指令集扩展（硬件方向）

> 这份文档用于把一个已完成的科研项目转交给一个全新会话（无上下文）。所有必要内容已**内联在本文件里**，你不需要读任何外部文件就能完全接上。
> **第一阶段只做调研与方案讨论，不写代码、不做实验、先不要搜索，除非学生明确要求。**

---

## 一、你是谁、在帮谁做什么

你在协助一名研究生做"RISC-V 上的全同态加密（FHE）加速"课题。前一阶段是**纯软件 RVV 向量化**，已基本完成。现在导师建议开一个**新的硬件方向**：在现有 RVV 实现之上，加**极少量自定义指令**（1~3 条），针对已暴露的痛点改善 PPA（性能/功耗/面积）。

**定位**：RVV 为底座 + 微量定制指令补热点。**不是**完整定制 ISA，**不是** ASIC 加速器，**不是**重写一套指令集。就是"RVV + a few custom instructions"的混合风格。

### 工作风格要求（学生反复强调，务必遵守）
- **先讲思路再动手**：动代码/实验前，先说清楚打算怎么做、为什么、有什么权衡，等学生确认。
- **绝不想当然下结论**：尤其对"反常但能自圆其说"的结果要存疑、要用证据（反汇编、实测）验证。**上一阶段 AI 多次把错误结论包装得很自洽，被学生抓出来**（例子见第六节，引以为戒）。
- **功能分区清晰**：文件、目录、职责划分干净。
- **每完成一部分就写报告**：阶段性文档化，便于溯源。
- **中文交流。**

---

## 二、上一阶段做了什么（背景）

**项目**：用 RVV 1.0 向量化 OpenFHE 的 CKKS 与 TFHE 热路径，不改 OpenFHE 算法，通过头文件注入 / 链接期替换（override.o + `--allow-multiple-definition`）完成集成。

**平台**：gem5 v24.1 O3 乱序核，RV64GCV，VLEN=512，12-wide issue，OpenFHE 1.3.1，MATHBACKEND=4。CKKS 用 N=4096；TFHE 用 STD128（N=1024, n=503）。计时用 `rdcycle`。

**向量化的原语**：Barrett 模乘（Shoup 变体）、ApproxSwitchCRTBasis（RNS 基变换）、Automorphism（Galois 置换）、ModAdd/Sub、TFHE 专属的 signed digit decomposition。**NTT 内核是复用 Rodrigues（见第五节），不是我们做的。**

### 三口径基线（理解所有数字必须先懂这个）
同一个 RVV 实现，对三种 scalar 基线分别测加速比：
- **纯标量**（`-march=rv64gc`，ISA 里没有 V）：编译器物理上无法生成任何向量指令，完全无向量化。代表"向量化总收益"。
- **自动向量化**（`-march=rv64gcv`，干净源码）：同一个编译器**会自动向量化**简单循环。这是**最保守、最诚实**的对比基线——"手写相对编译器的边际收益"。
- **手写对照组**：手写朴素标量内核（关掉自动向量化），对标文献的 kernel 级口径。

三种基线都用 llvm-objdump 在二进制层面验证过（纯标量库/二进制含 0 条向量指令）。

### 核心实测结果（gem5，全部端到端实测，单位 cycles）

| 操作 | 纯标量 | 自动向量化 | RVV | RVV/纯标量 | RVV/自动向量化 |
|------|--------|-----------|-----|-----------|----------------|
| NTT(1024) 单次（复用 Rodrigues 内核）| 109,780 | 47,001 | 6,678 | 16.4× | 7.04× |
| NTT(4096) 单次（复用 Rodrigues 内核）| 527,431 | 213,981 | 31,849 | 16.6× | 6.72× |
| EvalAdd | 740,685 | 157,704 | 159,301 | 4.65× | 1.0× |
| EvalMult(ct,pt) | 16.03M | 5.67M | 1.93M | 8.28× | 2.93× |
| EvalRotate | 45.15M | 20.85M | 6.81M | 6.63× | 3.06× |
| MatVec-64 端到端 | 1,575.7M | 620.0M | 220.7M | 7.14× | 2.81× |
| TFHE gate bootstrap | 718.6M | 283.8M | 93.4M | 7.70× | 3.04× |

**注意 EvalAdd = 1.0×**：ModAdd 是平凡循环，编译器自己就能自动向量化得和我们一样好，所以手写没有额外收益。这是个诚实锚点——它证明我们没夸大别的数字。**也说明：平凡 elementwise 操作不值得做硬件加速。**

---

## 三、上一阶段挖出的痛点（这是新方向的金矿，硬件该打的目标）

我们用 llvm-objdump 反汇编 + gem5 实测，定位了 RVV 实现里的真实瓶颈。**关键洞察：FHE 这些算子的瓶颈大多是访存/置换，不是算术。**

### 痛点 1：NTT 蝴蝶的置换/跨步访存（最有料）

NTT 蝴蝶（butterfly）的访存是**位反序置换**（bit-reversed permutation），不是连续访存。这导致两个方向都被这个访存模式卡住：

**(a) 编译器自动向量化路线**——用大量向量 shuffle 硬凑置换操作数。反汇编实证（自动向量化版 NTT 核心，21 条向量指令里大部分是 shuffle）：
```
vle64.v       v10, (s9)
vslidedown.vi v12, v10, 0x1     # ← 逐元素 shuffle 重排（昂贵）
vmv.x.s       a0,  v12
vslideup.vi   v12, v14, 0x1     # ← 再 shuffle 凑回去
...
vmul.vv / vmacc.vx              # Shoup 乘法（这部分是有用计算）
vmsle.vi / vadd.vv(masked) / vsub.vv   # 蝴蝶加减 + 模规约
```
`vslidedown/vslideup` 这些 shuffle 吃掉了大部分 SIMD 收益，编译器自动向量化 NTT 只到 2.3× over 纯标量。

**(b) Rodrigues 的 Korn-Lambiotte 路线（我们复用的）**——靠数据布局重排把访存变成"连续读 + 跨步写"，消除了 shuffle，所以能到 7×。**但代价是 strided store**：所有蝴蝶输出用 `vsse64`（stride=16 字节）写出。在 gem5 O3 里，`vsse64 vl=8` 被建模为 **8 次独立标量 store**，这个跨步存储的固定开销在每阶段向量迭代次数少时（小 N）会显著抵消 SIMD 收益。

**结论（硬件机会）**：NTT 的瓶颈本质是**置换/跨步访存**，不是算术。无论编译器（shuffle）还是 KL（strided store），都在为这个访存模式付代价。**一条高效的 butterfly / bit-reverse-permute 指令，或一个高效的 strided/permuted 访存单元，可能直接吃掉这块。** PQC 论文里有不少做 butterfly 专用指令的，但要和 RVV 现有的 `vrgather`/`vsse` 划清边界（为什么现有指令不够）。

### 痛点 2：Barrett/Shoup 模规约的指令链长（最稳、PQC 最经典）

我们的 Barrett 模乘是一长串：`vmulhu`（取高 64 位）→ 多步移位 → 条件减 q。完整的 128 位模规约流水线，编译器无法完整向量化（它只生成了乘法部分的 vmulhu，规约链做不全），导致编译器自动向量化 Barrett 仍比我们手写慢 **2.32×**。

**结论（硬件机会）**：PQC 的 RISC-V ISA 扩展里**最经典、最稳**的就是**一条 modular-multiply 指令**，把整个 Shoup/Barrett 规约塞进一条指令。收益清晰、面积小、先例多。这是最低风险的候选。

### 痛点 3（反例，不要碰）：LWE keyswitch 是内存瓶颈

我们试过手写 RVV 优化 TFHE 的 LWE keyswitch，**实测反而慢 3.9%**。因为它是从一个 ~400MB 的 keyswitch key 按**数据相关索引 gather**，瓶颈是 cache miss，不是计算。**加算术指令救不了它，这不是 ISA 扩展能打的目标**——除非动的是访存/cache 子系统（那是另一个层面的工作）。**新会话不要在这上面浪费时间。**

---

## 四、可以参考的文献方向（Rodrigues TCHES 2025，我们复用的工作）

**Rodrigues et al., "Accelerating NTT with RISC-V Vector Extension for Fully Homomorphic Encryption", TCHES 2025.** 关键点（供你理解贡献边界和 NTT 来源）：
- 用 RVV 向量化 NTT/INTT。选 **Korn-Lambiotte（NTT）/ Pease（INTT）** 公式，因为它们访存是固定步幅（vs Cooley-Tukey/Gentleman-Sande 的 scatter 访存，向量化效率差）。
- 模约减用 **Shoup**（针对常数模乘，预计算 `b_inv`，用 `vmulh` 取高位）。
- 通过头文件注入集成进 OpenFHE。
- 评测在 **CKKS/BGV/BFV**——**没有做 TFHE**。
- NTT 加速 5~7×（FPGA VPU），gem5 大 VLEN 下最高到 ~27×；端到端 bootstrapping 1.94×。
- 他们发现并修了一个 **gem5 bug**：对 strided 向量访存的 micro-op 加了假依赖（dummy 寄存器），破坏 ILP；他们 fork 了 gem5 修复（`Alexandre425/gem5` 的 `vlstride-microop` 分支）。**这条对硬件方向有用**——它说明 strided 访存在现有 RVV 实现里本身就有微架构层面的痛点。

**新方向调研时该找的 PQC ISA 扩展工作**（关键词供你搜，但先别搜，等学生确认）：
- Kyber/Dilithium 的 RISC-V 指令集扩展，加 modular arithmetic 指令（modmul/modadd）的；
- 加 NTT butterfly / 蝴蝶专用指令的；
- **"RVV/向量 + 少量 custom 指令"混合**风格的（正好是我们的定位），而非纯 ASIC/纯定制 ISA。

---

## 五、上一阶段贡献的归属（重要，别搞错）

- **NTT 内核（Korn-Lambiotte 向量化）= Rodrigues TCHES 2025 的工作，我们复用，不是我们的贡献。** 表里 NTT 行只是 context。
- **我们自己的贡献**：Barrett 模乘、ApproxSwitchCRTBasis、Automorphism、ModAdd、TFHE 专属 SignedDecompose 的向量化与集成；TFHE 门 bootstrapping 的端到端 RVV 化与实测（Rodrigues 没做 TFHE）；三口径基线方法学 + qemu/gem5 拆分测量法。

新方向同样要注意：如果做 Barrett 模乘指令，要清楚 PQC 已有大量先例，我们的差异化在于"用在 FHE 的 RVV 实现上、针对我们实测的痛点"，不要把别人的 modmul 指令当成自己的发明。

---

## 六、上一阶段 AI 犯过的错（务必引以为戒）

学生在上一阶段多次抓出 AI 自洽的错误结论。**这正是为什么"不要想当然"是硬要求**：

1. **基线污染**：AI 反复说"NTT 加速比 1×、是架构墙"，自圆其说了很久。学生一句"收益为 1 不正常"，追查发现是 scalar 基线库被向量 NTT 注入污染了（两侧跑同一套向量代码），真实加速是 7× 不是 1×。**之前所有 CKKS/TFHE 数字都因此被低估。**
2. **反汇编搞混函数**：AI 说"编译器对 NTT 零向量指令、完全做不了"。学生问"那为什么自动向量化比纯标量快"，发现 AI 把 FTT wrapper 和 NTT core 两个函数搞混了，真相是编译器向量化了但用 shuffle 很笨。
3. **该实测却外推**：AI 用分量外推 TFHE。学生提出预生成密钥做端到端实测，发现外推漏算了 ~40%（LWE keyswitch + 框架开销）。

**教训：涉及反汇编/性能结论时，先用 llvm-objdump 或 gem5 实测验证，别凭直觉下结论；遇到"太顺"的解释要警惕。**

---

## 七、第一阶段任务 & 需要先和学生确认的问题

**第一阶段（只做这些，先不搜不写）**：
1. 调研 PQC 的 RISC-V 轻量 ISA 扩展（重点 modmul / NTT butterfly / RVV+custom 混合风格）。
2. 把候选痛点做对比：**Barrett 模乘指令（稳、经典、面积小）** vs **NTT permute/butterfly 指令（亮、难、和 vrgather 边界要划清）**——比收益、面积代价、实现难度、与 RVV 现有指令的边界。
3. 输出方向选型建议。

**主动向学生提出这两个现实问题**（很关键）：
- **PPA 评估手段**：现在只有 gem5（功能+时序仿真），**给不了 power 和 area**。要谈 PPA 的 P 和 A，需要 RTL + 综合工具链，或引用工艺数据。请确认导师那边有没有 RTL/综合的条件——这决定了我们是能给真实面积/功耗数，还是只能定性 + 引文献。
- **"少量"的边界**：到底加几条指令？倾向 1~3 条精准打热点，而非 butterfly/twiddle/permute 一整套。

**开场建议**：先把第三节两个痛点（Barrett vs NTT permute）和上面两个现实问题跟学生聊清楚，确认先打哪个、PPA 怎么评，再往下走。**先不要搜索、不要写任何东西。**
