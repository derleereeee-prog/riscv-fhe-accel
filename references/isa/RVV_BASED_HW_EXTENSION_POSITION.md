# RVV-based FHE 硬件扩展研究定位

日期：2026-07-07

## 核心想法

我们已经有了一套能在支持 RVV 的 RISC-V 核上运行的 FHE 软件并行化加速方案。这个阶段证明的是：不改变 OpenFHE 算法，只利用 RVV，就可以把 CKKS / TFHE 的若干热路径加速起来。

下一阶段的问题不是“重新设计一个 FHE ASIC”，也不是“在 RISC-V 外面挂一个巨大的 FHE 加速器”。我们想讨论的是：

> 如果我是一家 RISC-V / RVV 芯片团队，例如某个支持 RVV 的玄铁类处理器团队，已经有一颗能跑通 RVV 的核，那么为了让 FHE 这类 workload 跑得更好，是否值得在现有 RVV 基座上增加少量硬件功能？

换句话说，这是一种 **RVV-based hardware extension** 的研究，而不是独立 FHE accelerator 的研究。

## 研究视角

我们的出发点是：

- 软件侧已经有真实的 FHE/RVV workload 和端到端 benchmark；
- 当前性能瓶颈已经通过 gem5、反汇编和 profiling 暴露出来；
- 如果某些瓶颈反复出现在 FHE workload 中，那么可以问：用少量面积换取额外性能是否值得？

一个直观例子是：

> 假设在现有 RVV 核上增加约 10% 面积，能够显著改善 FHE 热路径性能，那么这可能成为说服芯片团队加入该功能的理由。

这里的关键不是追求最大加速比，而是关注 **小硬件改动是否能带来足够清晰的软件收益**。

## 与传统 FHE/PQC 硬件加速的区别

很多 PQC / FHE 硬件工作采用的是专用 accelerator 思路：在通用 RISC-V 核旁边挂一个较大的密码计算模块，专门处理 NTT、模乘、key switching 或完整 FHE 算子。

我们的定位不同：

- 仍然以 RISC-V + RVV 核为主体；
- 软件仍然运行在通用处理器和 RVV 编程模型上；
- 只考虑少量、针对热点的硬件增强；
- 目标是增强现有 RVV 核对 FHE workload 的适配性，而不是取代 RVV 或旁路整套计算。

因此，这个方向更接近：

> RVV as the base + a few FHE-aware hardware extensions.

而不是：

> CPU + large standalone FHE accelerator.

## 当前阶段边界

当前阶段先只明确研究定位和问题边界：

- 不急着选择具体指令；
- 不急着修改 gem5；
- 不急着设计 RTL；
- 先弄清楚现有 gem5/RVV baseline、真实 RVV 微架构、以及 FHE 热点之间的关系。

后续如果继续推进，再讨论具体候选扩展、性能评估和硬件代价。

