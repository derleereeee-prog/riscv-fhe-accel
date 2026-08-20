# 网页端调研 Prompt：真实 RVV 微架构与 RVV-based 扩展定位

## 使用方式

把下面这段 prompt 复制到网页端新会话中使用。目标是做调研与解释，不写代码、不做实验。

---

## Prompt

我正在做一个 RISC-V / RVV / FHE 加速相关研究。前一阶段已经完成了 OpenFHE 中 CKKS / TFHE 热路径的软件 RVV 向量化，并在 gem5 上做了 benchmark。现在我准备进入硬件方向，但不是做独立 FHE ASIC，也不是在 RISC-V 核外面挂一个巨大的专用加速器，而是想研究：

> 以现有 RVV 核为基座，是否可以加入少量 FHE-aware 的硬件扩展，让 FHE workload 跑得更好。

请你帮我系统梳理真实 RVV 微架构。我的目标不是马上设计指令，而是先理解硬件基础。

请重点回答以下问题：

1. **普通 RISC-V scalar core 和 RVV core 的架构差异**
   - scalar RISC-V core 通常有哪些主要模块？
   - 加入 RVV 后，硬件上新增了哪些模块？
   - RVV 是如何和原来的 scalar pipeline 交互的？
   - RVV 指令是由 scalar core 直接执行，还是下发给 vector unit？

2. **RVV 微架构的核心组成**
   - vector register file 如何组织？
   - VLEN、SEW、LMUL、VLMAX 在硬件上意味着什么？
   - lane-based RVV 和 monolithic vector datapath 有什么区别？
   - vector ALU、vector multiplier、mask unit、reduction unit、permutation unit 分别负责什么？
   - vector load/store unit 如何支持 unit-stride、strided、indexed gather/scatter？

3. **RVV 和“RISC-V based ASIC / coprocessor”的区别**
   - 如果一个设计是在 RISC-V 核旁边挂一个 NTT/FHE/PQC accelerator，它和 RVV-based extension 有什么区别？
   - RVV-based 的优势和限制是什么？
   - 什么样的硬件改动仍然可以称为“增强 RVV 核”，什么样的改动已经更像“外挂加速器”？

4. **对 FHE workload 的启发**
   我的 FHE workload 主要有：
   - Barrett / Shoup modular multiplication；
   - NTT butterfly；
   - strided / permuted memory access；
   - automorphism / permutation；
   - key switching 中的大量多项式乘加和内存访问。

   请从 RVV 微架构角度解释：
   - 哪些瓶颈更像 vector ALU / multiplier 问题？
   - 哪些瓶颈更像 permutation / cross-lane network 问题？
   - 哪些瓶颈更像 vector LSU / cache / memory system 问题？
   - 哪些瓶颈不适合用少量 ISA 扩展解决？

5. **推荐阅读材料**
   请给出适合我继续阅读的真实 RVV 微架构资料，优先包括：
   - Ara / Ara2 / AraXL；
   - Saturn；
   - Vicuna；
   - Spatz / Ocelot / BOOM vector engine；
   - RVV permutation unit 论文；
   - RISC-V Vector Primer 中最相关章节。

   对每个材料，请说明它适合回答什么问题，而不是只列标题。

输出要求：

- 用中文回答。
- 不要泛泛介绍 RVV ISA 语法，我更关心微架构。
- 不要急着提出具体 FHE custom instruction。
- 重点帮我建立“RVV core 是什么硬件结构”的 mental model。
- 最后给出一个简短总结：为什么理解 RVV 微架构是区分 RVV-based extension 和 RISC-V-based accelerator 的前提。

