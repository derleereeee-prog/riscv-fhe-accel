# Ara2 微架构基线

日期：2026-07-07

本说明记录了我们为什么拉取 Ara、它能教给我们什么，以及在 FHE/RVV 项目的下一阶段硬件扩展中应如何使用它。

## 为什么是 Ara2

Ara 是一个公开的 RTL 实现，它是一个与 CVA6 标量核心耦合的 RVV 向量单元。本地仓库位于：

* `external_repos/ara`

该仓库的 README 声明，Ara 是“一个作为 CVA6 核心协处理器工作的向量单元”，并支持 RISC-V Vector Extension 1.0。Ara2 论文进一步将 Ara2 描述为一个开源 RVV 1.0 处理器，在 22nm 工艺下具有 2–16 lane 的 PPA 表征。

对于我们的项目，Ara2 还不是执行平台。它的直接作用是作为一个微架构参考：

* 使用 gem5 作为当前周期级软件评估基线。
* 使用 Ara2 来理解一个真实的 RVV 实现包含什么。
* 使用像玄铁这样的商用 RVV 核心作为产业动机，但不作为可检查的 RTL。

## Ara2 是什么

Ara2 最好理解为：

`CVA6 标量核心 + Ara 向量协处理器 + AXI 存储器接口`

标量核心仍然负责取指并控制架构指令流。向量指令会被检测到，并通过一个加速器接口发送给 Ara。然后 Ara 对向量工作进行解码、调度和执行。

这正是我们在研究叙事中需要的区别：

* 标量 RISC-V 核心：普通整数/控制代码、标量寄存器、指令流。
* 支持 RVV 的核心：标量核心加上一个向量子系统，包含向量 CSR、VRF、向量功能单元、向量存储器单元以及跨 lane 支持。
* 基于 RVV 的扩展：在这个向量子系统内部或附近的小改动。
* 大型 FHE 加速器：连接在核心旁边的独立专用应用块，更接近 ASIC 风格的加速器。

我们的预期方向属于第三类，而不是第四类。

## 顶层硬件图

在顶层，Ara 具有可配置的 RVV 参数，例如 `NrLanes` 和 `VLEN`，以及连接到 CVA6 和 AXI 存储器的接口。在内部，顶层模块计算每个 lane 的向量寄存器容量：

* `MaxVLenPerLane = VLEN / NrLanes`
* `VRFSizePerLane = MaxVLenPerLane * 32`

重要的硬件模块包括：

| 模块                 | 作用                                                                |
| ------------------ | ----------------------------------------------------------------- |
| `ara_dispatcher`   | 从 CVA6 接收向量指令，维护向量 CSR 状态，解码 RVV 指令，检查合法性，并在需要时注入 reshuffle 微操作。  |
| `ara_sequencer`    | 将解码后的向量工作调度到 lanes 和特殊处理单元，跟踪 hazard 和指令完成。                       |
| `lane`             | 向量机器的一片。包含 VRF 的一个切片以及算术执行单元。                                     |
| `vector_regfile`   | 每个 lane 的分 bank 向量寄存器存储。                                          |
| `vector_fus_stage` | 每个 lane 的执行阶段，包含 `valu` 和 `vmfpu`。整数乘法支持位于 MFPU/乘法器侧，而不仅仅是标量 ALU。 |
| `vlsu`             | 专用向量加载/存储单元，使用 AXI，并在启用时使用 CVA6 MMU 支持。                           |
| `sldu`             | Slide 单元。处理向量 slide 操作以及需要访问整个 VRF/lane 组织结构的字节 reshuffling。      |
| `masku`            | 掩码/谓词单元以及掩码级操作。                                                   |

顶层注释说 Ara 具有 `NrLanes + 4` 个处理单元：lanes、向量加载单元、向量存储单元、slide 单元和 mask 单元。这一点很重要，因为真实的向量核心不仅仅是“N 个 ALU”；存储器、slide/permutation、mask 和 dispatch 都是独立结构。

## Lane 组织

每个 lane 包含向量寄存器文件的一部分以及执行单元。Ara 的 lane 模块定义：

* `MaxVLenPerLane = VLEN / NrLanes`
* `VRFSizePerLane = MaxVLenPerLane * 32`
* `DataWidth = $bits(elen_t)`

在实践中，每个 lane 有一个 64-bit 数据通路，并拥有全部 32 个架构向量寄存器的一个切片。Ara 通过增加 lanes 来扩展，同时保持规则的 lane 结构。

默认公开配置大约保持每个 lane 1024-bit 的 VLEN：

| 配置            | Lanes |  VLEN |
| ------------- | ----: | ----: |
| `2_lanes.mk`  |     2 |  2048 |
| `4_lanes.mk`  |     4 |  4096 |
| `8_lanes.mk`  |     8 |  8192 |
| `16_lanes.mk` |    16 | 16384 |

默认配置链接到 4 lanes。这比我们当前的 gem5 软件基线宽得多，后者使用 `VLEN=512`。因此，不应把 Ara2 当作当前 gem5 配置的直接替代品。

## 指令流

一个有用的心智模型：

1. CVA6 取指并到达一条向量指令。
2. 当该指令不再是 speculative 时，CVA6 将该指令以及所需的标量操作数发送给 Ara。
3. `ara_dispatcher` 完整解码该向量指令，更新/读取向量 CSR 状态，执行合法性检查，并可能注入 reshuffle 微操作。
4. `ara_sequencer` 将工作发送到 lanes、VLSU、SLDU 或 MASKU。
5. Lanes 通过 operand requesters/queues 从它们的 VRF 切片读取操作数。
6. 每个 lane 的功能单元执行算术/逻辑/乘法工作。
7. VLSU 通过 AXI 处理向量存储器操作。
8. SLDU 处理 slides 以及一些跨 lane/字节布局移动。
9. 结果被写回到每个 lane 的 VRF 切片中。
10. Ara 根据需要向 CVA6 报告完成或异常。

这解释了为什么 RVV 硬件性能有几个可能的瓶颈：

* 标量到向量的 dispatch 速率，
* 向量指令长度和摊销，
* 每个 lane 的 ALU/乘法器吞吐量，
* VRF banking 和操作数带宽，
* 存储器带宽和地址生成，
* 跨 lane slide/permutation 路径，
* mask 处理，
* 存储器操作的异常/MMU 交互。

## RVV 1.0 字节布局与 Reshuffling

一个特别重要的 Ara2 细节是字节布局。Ara2 将连续元素分配给连续 lanes，以支持混合宽度 RVV 操作。这造成了一个真实的硬件问题：如果同一个向量寄存器之后以不同的 EEW 来解释，物理字节布局可能需要 reshuffling。

Ara 在 dispatcher 中跟踪每个向量寄存器的 effective element width，并在需要时注入 reshuffle 操作。Ara2 论文指出，reshuffling 由 slide 单元执行，并且 RTL 具有用于 `RESHUFFLE` 的显式 dispatcher 状态。

对于我们的 FHE 代码，这很有用，因为它告诉我们：

* 保持稳定的 SEW/EEW 纪律不仅仅是编译器整洁性问题；它可以避免真实的硬件工作；
* 混合宽度模算术可能在真实 RVV 硬件上造成隐藏的 reshuffle 成本；
* 即使源代码看起来像是算术密集型代码，SLDU/permutation 压力也可能很重要。

## VLSU 与存储器

Ara 有一个专用向量加载/存储单元。RTL 注释说它专门用于向量加载和存储，并且不保证与 Ariane 自身的加载/存储单元之间的并发性/一致性。

VLSU 包含：

* 地址生成，
* 向量加载单元，
* 向量存储单元，
* AXI 存储器接口，
* 可选的 CVA6 SV39 MMU 交互，
* 向量存储器操作的异常处理。

这告诉我们，“RVV 存储器性能”不仅仅是一个缓存参数。它取决于地址生成、向量加载/存储发射、AXI 流量、masking 和 VRF 写回。我们的 gem5 DRAM/cache 模型对于动态存储器效应很有用，但它不会暴露这种 Ara 风格的内部向量 LSU 结构。

## SLDU 与 Permutation

Ara 的 slide 单元处理向量 slide 指令，并且需要访问整个向量寄存器文件。RTL 注释明确说 slides 需要 whole-VRF 访问。Ara2 论文也将 slide 单元识别为 reshuffling 和可扩展性的重要部分。

这对于 FHE 是一个强烈线索：

* NTT 和 pointwise multiply 主要是算术/加载-存储。
* Automorphism/rotation/key-switching 可能涉及非平凡的数据移动。
* 如果 RVV 代码使用 slide、gather、indexed load/store 或混合 EEW，那么 SLDU 或相关跨 lane 路径可能会成为可见瓶颈。

所以我们不应只考虑“添加模乘硬件”。我们还应询问 FHE 的数据布局和 permutation 模式是否会对现有 RVV 跨 lane 机制造成压力。

## 与我们的 gem5 模型的关系

当前 gem5 设置：

* 启用了 RVV ISA 的 RISC-V O3 CPU。
* `VLEN=512`。
* `gem5-model/func_units.py` 中的抽象向量功能单元。
* Cache/DRAM 单独建模。
* 配置继承自/兼容 Rodrigues RVV NTT 基线。

Ara2：

* 与 CVA6 耦合的真实 RTL 向量协处理器。
* 基于 lane 的设计。
* 公开配置从 2 到 16 lanes。
* 默认 4 lanes 和 VLEN 4096。
* 显式 VRF 切片、VLSU、SLDU、MASKU、dispatcher、sequencer。
* 提供 RTL 仿真和 VCD dumping，但需要 submodules/toolchain 设置。

因此：

* gem5 仍然是当前软件加速数字的主要平台。
* Ara2 是硬件可行性和微架构放置的现实锚点。
* 在兼容假设下重新运行 workloads 之前，我们不应直接比较我们的 gem5 cycle counts 和 Ara2 cycle counts。
* 第一个有用的桥梁是概念映射，而不是立即替换 benchmark。

近似映射：

| gem5 概念                | Ara2 硬件概念                              | 注意事项                                          |
| ---------------------- | -------------------------------------- | --------------------------------------------- |
| `SimdAdd`, `SimdAlu`   | 每个 lane 的 `valu`                       | gem5 使用固定的抽象操作 latency/counts。                |
| `SimdMult`             | 每个 lane 的乘法器/MFPU 路径                   | Ara2 有 operand queues、VRF 访问和 writeback 约束。   |
| 向量加载/存储                | `vlsu`, `vldu`, `vstu`, `addrgen`, AXI | gem5 建模 cache/memory timing，但不建模这个精确的内部 VLSU。 |
| 向量 permutations/slides | `sldu`, mask/gather 路径                 | gem5 的抽象 FU 模型可能隐藏跨 lane 成本。                  |
| 向量寄存器文件                | 每个 lane 的分 bank `vector_regfile`       | gem5 不暴露物理 VRF banking/layout。                |
| 标量/向量 issue            | CVA6-to-Ara dispatcher 路径              | gem5 O3 issue 模型不是 CVA6/Ara。                  |

## 下一步用 Ara2 做什么

短期：

* 从 RTL 和论文构建一个微架构图。
* 识别哪些 Ara 模块对应我们的 FHE 热点操作。
* 将 Ara2 的 lane/VLEN 假设与我们的 gem5 `VLEN=512` 设置进行比较。
* 决定边缘端叙事是否应使用 2-lane Ara2 作为现实锚点。

中期：

* 使用 Ara 自带的 apps 和 `rvv-bench` 来学习它的 benchmark 流程。
* 考虑将一个小型 FHE kernel，可能是 NTT 或一个模乘 microbench，移植到 Ara 的 `apps` 风格中。
* 使用 Ara 的 ideal dispatcher mode 将标量 dispatch 瓶颈与向量 datapath/memory 瓶颈分离。
* 仅在 workload 足够小且足够稳定、适合 power-style analysis 之后，再使用 VCD dumping。

尚不应该：

* 不要立即用 Ara RTL 替换 gem5 来进行所有 FHE 测量。
* 不要立即向 Ara 添加自定义指令。
* 不要假设 Ara2 PPA 数字可以转移到玄铁或我们的 gem5 基线。

## FHE 的首批硬件问题

基于这次阅读，第一批候选瓶颈问题是：

1. FHE 模算术是否受限于每个 lane 的 multiply/reduction 吞吐量？
2. Key-switch/rotation 是否受限于向量存储器带宽和地址生成？
3. Automorphism 和 layout transforms 是否会对 SLDU/gather/indexed memory 路径造成压力？
4. 混合宽度算术是否会造成 EEW reshuffling 成本？
5. 我们的 kernels 是否足够 long-vector，以摊销 scalar-to-vector dispatch？
6. 一个小型 RVV-local extension 更适合放置在 `valu`/multiplier、`vlsu` 还是 `sldu` 中？

在这个阶段，Ara2 的主要价值是让这些问题具体化。

## 来源

* Ara 仓库 README：`external_repos/ara/README.md`
* Ara 顶层 RTL：`external_repos/ara/hardware/src/ara.sv`
* Ara lane RTL：`external_repos/ara/hardware/src/lane/lane.sv`
* Ara VLSU RTL：`external_repos/ara/hardware/src/vlsu/vlsu.sv`
* Ara SLDU RTL：`external_repos/ara/hardware/src/sldu/sldu.sv`
* Ara 配置文件：`external_repos/ara/config`
* Ara2 论文：“Ara2: Exploring Single- and Multi-Core Vector Processing with an Efficient RVV 1.0 Compliant Open-Source Processor”，arXiv:2311.07493
