# 当前 gem5 RVV 模型基线说明

日期：2026-07-07

目的：说明本项目目前所有 RVV cycle 数对应的 gem5 硬件模型到底是什么。本文只描述现有模型，不讨论新增 ISA 指令。

重要更新：当前 gem5 配置应理解为 **Rodrigues-compatible gem5 RVV baseline**，即为了与 Rodrigues et al. 的 RVV NTT / FHE 工作保持可比而采用的高性能 O3 RVV 仿真基线。它不是随手设定的机器，也不是某个真实 RVV RTL 核的精确复刻。

---

## 1. 总体结论

当前模型不是某个真实 RVV RTL 核的精确复刻，而是一个 **gem5 RiscvO3CPU + RVV ISA + 抽象向量功能单元** 的时序模型。它的定位是：

> 与 Rodrigues RVV NTT 工作对齐的高性能 gem5 RVV baseline，用于保证软件阶段结果与已有 RVV/FHE 文献可比。

因此，当前主配置不应直接修改。若要探索其他硬件假设，应新增 sensitivity / alternative configs，而不是覆盖这个 baseline。

它适合回答：

- 同一模型下，scalar / auto-vectorized / hand-written RVV 的相对 cycle 差异；
- 哪类指令链在当前 OoO + RVV 模型上成为瓶颈；
- unit-stride、strided、indexed 向量访存对 cache/memory 的压力趋势；
- VLEN、SIMD FU 数量、SIMD load/store FU 数量变化带来的趋势。

它不能直接回答：

- RVV 硬件面积；
- RVV 硬件功耗；
- 某条 custom instruction 的真实 PPA；
- 某个具体 RVV 核（Ara、XuanTie、Andes、Saturn 等）的精确表现；
- permutation/crossbar/VRF port/LSU 内部 RTL 代价。

因此，如果下一阶段做 ISA 扩展，需要先选定或构造一个 RVV 微架构基线，再讨论 custom instruction 接在哪里。

---

## 1.1 是否需要修改当前配置

结论：**不建议修改当前主配置。**

理由：

- 软件阶段所有三口径结果都基于这套配置，直接修改会破坏历史结果的可比性。
- 该配置与 Rodrigues RVV NTT / FHE 工作同类，可作为论文中的 primary performance baseline。
- 真正需要补的是配置来源、适用范围和敏感性分析，而不是把主配置改掉。

建议做法：

- 保留当前 [gem5-model/main.py](/home/derleere/NTT-RVV-project/gem5-model/main.py) 作为 `Rodrigues-compatible O3 RVV baseline`。
- 后续新增参数扫描或替代硬件配置，例如：
  - `VLEN = 128 / 256 / 512 / 1024`
  - `simd_fus = 1 / 2`
  - `simd_ldst = 1 / 2 / 4 / 8`
  - cache / memory 另做低优先级扫描
- 若进入 ISA 扩展阶段，再另选开源 RVV RTL 作为 PPA 基线。

---

## 2. 系统级配置

来源：[gem5-model/main.py](/home/derleere/NTT-RVV-project/gem5-model/main.py)

| 项目 | 当前配置 |
|------|----------|
| gem5 版本 | 24.1.0.2（日志显示编译时间 2026-04-10） |
| CPU | `RiscvO3CPU` |
| ISA | `RV64GCV`，RVV enabled |
| VLEN | 默认 `512` bit，可用 `--vlen` 覆盖 |
| ELEN | 日志显示 `64` bit |
| 时钟 | 1 GHz |
| 内存模式 | timing |
| 模拟内存 | 8 GiB |
| DRAM | `DDR3_1600_8x8` |
| cache line | 128 B |
| 运行模式 | syscall emulation（SE），不是 full-system |

日志中每次运行都会确认：

```text
RVV enabled, VLEN = 512 bits, ELEN = 64 bits
```

定位说明：`VLEN=512` 是当前最重要的文献对齐参数。它使我们的 NTT/RVV 软件实验可以和 Rodrigues 的 gem5 RVV 配置放在同一类口径下讨论。

---

## 3. OoO 核心参数

来源：[gem5-model/main.py](/home/derleere/NTT-RVV-project/gem5-model/main.py)

| 参数 | 配置 |
|------|------|
| ROB | 630 |
| IQ | 630 |
| Load Queue | 630 |
| Store Queue | 100 |
| issue width | 12 |
| rename width | 12 |
| dispatch width | 8 |
| squash width | 32 |
| DTB size | 96 |
| forward/back communication buffer | 100 / 100 |
| physical vector registers | 当前脚本为 768 |

注意：根目录旧 `m5out/config.ini` 是 2026-05-19 生成的，里面 `numPhysVecRegs=384`，早于当前 `main.py`。更新的 `benchmark/m5out/config.ini` 是 2026-06-10，显示 `numPhysVecRegs=768`，应以后者或新的运行输出为准。

这些参数应理解为高性能 O3 baseline，而不是低功耗 RVV MCU baseline。它们适合展示“如果有较强乱序核和 RVV 资源，软件向量化能带来什么收益”；不适合直接外推到 XuanTie E907、SiFive U 系列或其他边缘核。

---

## 4. cache / memory 层次

来源：[gem5-model/caches.py](/home/derleere/NTT-RVV-project/gem5-model/caches.py)

| 层级 | 配置 |
|------|------|
| L1I | 32 KiB, 4-way, latency 1/1/1, MSHR 8 |
| L1D | 64 KiB, 4-way, latency 2/2/2, MSHR 32 |
| L2 | 1 MiB, 16-way, latency 5/5/5, MSHR 32 |
| L3 | 32 MiB, 16-way, latency 20/20/20, MSHR 32 |
| L1 prefetcher | stride prefetcher degree 1 |
| L2 prefetcher | tagged prefetcher degree 8 |
| DRAM | DDR3-1600 |

这意味着当前模型的 memory system 比很多边缘 RVV MCU 更强，尤其是 32 MiB L3 和大 OoO 窗口。把结果外推到低功耗核时必须谨慎。

---

## 5. 向量功能单元模型

来源：[gem5-model/func_units.py](/home/derleere/NTT-RVV-project/gem5-model/func_units.py)

### 5.1 SIMD compute FU

`CustomSIMD.count = 2`，可用 `--simd-fus` 覆盖。

主要 op class：

| op class | latency | pipelined |
|----------|---------|-----------|
| SimdAdd | 2 | yes |
| SimdAlu | 4 | yes |
| SimdCmp | 4 | yes |
| SimdMisc | 3 | yes |
| SimdMult | 5 | yes |
| SimdMultAcc | 5 | yes |
| SimdShift | 3 | yes |
| SimdDiv | 24 | no |
| SimdReduce* | 1 | yes |
| SimdConfig | 1 | yes |

解释：

- `vmul`、`vmulhu` 等会被映射到 `SimdMult`，在模型中是 5-cycle latency、pipelined。
- `vadd/vsub` 等对应 `SimdAdd`。
- `vsrl/vsll/vsra` 对应 `SimdShift`。
- `vsetvli` 类配置指令对应 `SimdConfig`。
- 这些是 gem5 opClass 级别的抽象延迟，不是某个 RVV multiplier 或 permutation RTL 的真实门级延迟。

### 5.2 SIMD vector load/store FU

`CustomSIMDLdSt.count = 8`，可用 `--simd-ldst` 覆盖。

所有 vector load/store op class 在 FU 层 latency 都是 1-cycle、pipelined：

| op class | latency | pipelined |
|----------|---------|-----------|
| SimdUnitStrideLoad/Store | 1 | yes |
| SimdStridedLoad/Store | 1 | yes |
| SimdIndexedLoad/Store | 1 | yes |
| SimdSegmentedLoad/Store | 1 | yes |
| SimdWholeRegisterLoad/Store | 1 | yes |

关键含义：

- FU 层没有显式建模真实 indexed gather/scatter 的地址生成网络、bank conflict、crossbar 面积、LSU 内部端口等。
- 实际开销主要来自 gem5 将向量访存拆成 micro-op、内存依赖、cache/memory 层次、队列资源等。
- 因此，当前模型可看趋势，但不能直接说明真实 `vsse/vlse/vloxei/vsoxei` 硬件代价。

---

## 6. 参数来源状态

当前配置的参数来源可以分成几类：

| 参数/模块 | 当前值 | 来源状态 | 说明 |
|-----------|--------|----------|------|
| gem5 + RiscvO3CPU + RVV | gem5 24.1.0.2 | gem5 仿真框架 | 标准 gem5 可配置 O3 CPU + RISC-V ISA 模型 |
| VLEN | 512 bit | Rodrigues 对齐 | 用于与 RVV NTT / FHE 文献保持可比 |
| ELEN | 64 bit | RVV/FHE 数据类型需求 | 本项目核心数据是 64-bit residues |
| O3 宽核参数  | ROB/IQ/LQ=630, issue=12 | 高性能 baseline 假设 | 脚本注释为 `Zen 5-like configuration`；不是 RVV RTL 校准值 |
| cache hierarchy | L1D 64KiB, L2 1MiB, L3 32MiB | 高性能 baseline 假设 | 可类比服务器/桌面 CPU；不是边缘 RVV MCU |
| cache line | 128 B | 项目设定 | 对向量访存有利；需在报告中标注 |
| SIMD compute FU | count=2 | 项目设定 / 可扫参数 | 建议后续 sensitivity sweep |
| SIMD load/store FU | count=8 | 项目设定 / 可扫参数 | 对 strided/indexed 访存影响很大，建议重点扫描 |
| SIMD op latency | `SimdMult=5`, `SimdShift=3`, etc. | gem5 opClass 抽象 | 不是 RTL 门级延迟 |
| memory size | 8 GiB | 稳定性修补 | 原 2 GiB 不够 OpenFHE workload |
| `SimdDiv` FU | 24-cycle non-pipelined | 稳定性修补 | 避免 gem5 遇到 SimdDiv opClass panic |
| `forwardComSize/backComSize` | 100 / 100 | 稳定性修补 | 防止大 LQ 下 writeback/commit buffer 问题 |
| `numPhysVecRegs` | 768 | 稳定性/资源修补 | 旧运行曾有 384；新 benchmark config 显示 768 |

因此，本文不把当前参数称为“真实硬件参数”，而称为：

> Rodrigues-compatible high-performance O3 RVV simulation baseline.

---

## 7. 现有模型与 RVV 硬件的关系

当前 gem5 模型包含：

- RVV ISA 语义；
- VLEN/ELEN 对每条向量指令元素数的影响；
- OoO 调度、rename、ROB/IQ/LQ/SQ 资源；
- opClass 延迟和 FU 数量；
- cache/memory timing；
- vector instruction 拆分成 micro-op 后对队列和 memory system 的压力。

当前 gem5 模型不包含或没有精确展开：

- 具体 vector lane 数量；
- VRF bank 数量、端口数量、读写冲突；
- cross-lane permutation network 结构；
- `vrgather/vslide/vcompress` 的真实 crossbar / network 延迟与面积；
- indexed/strided LSU 的真实地址生成器、miss 合并、bank conflict；
- 新指令带来的 decoder、bypass、writeback、routing 面积；
- power / area。

所以它更像一个“高性能 OoO RVV CPU 抽象模型”，不是“可直接综合的 RVV 硬件基线”。

---

## 8. 对本项目既有结论的影响

既有三口径性能结论仍然有效，但含义要限定为：

> 在 Rodrigues-compatible gem5 O3 RVV baseline 下，手写 RVV 相对纯标量/自动向量化的 cycle 改善。

它们可以支撑：

- 软件 RVV 优化是否真实有效；
- 编译器自动向量化能否覆盖热点；
- 哪些 RVV 指令链最热；
- 哪些模式是算术瓶颈，哪些是访存/置换瓶颈。

它们不能直接支撑：

- custom instruction 的面积收益；
- custom instruction 的能耗收益；
- 某个真实 RISC-V RVV 核上的绝对加速比；
- “PPA 改善”中的 P 和 A。

---

## 9. 下一步需要补的硬件基线

在讨论 ISA 扩展前，应建立一份“RVV 硬件基线”：

1. 选 1-2 个公开 RVV 微架构作为参照，例如 Ara / Saturn / Vicuna / commercial RVV whitepaper。
2. 对照 RVV primer，整理：
   - lane 组织；
   - vector register file；
   - LMUL/SEW 对 register grouping 的影响；
   - vector ALU / multiplier；
   - permutation/cross-lane network；
   - vector LSU，对 unit-stride / strided / indexed 的支持方式。
3. 把 gem5 opClass 映射到真实硬件模块：
   - `SimdMult` ↔ vector multiplier；
   - `SimdAdd/Shift/Cmp` ↔ vector ALU；
   - `SimdStrided/IndexedLoadStore` ↔ vector LSU + address generation + memory system；
   - `SimdMisc` 可能覆盖 permutation/other RVV ops，需要进一步用反汇编和 gem5 stats 验证。
4. 再讨论 custom instruction 接入点：
   - modular multiply 指令：接 vector ALU/multiplier datapath；
   - NTT butterfly 指令：接 vector ALU + multiplier + maybe permutation path；
   - permuted/strided memory 指令：接 vector LSU / address generation / memory coalescing path。

---

## 10. 建议的论文/报告表述

建议以后这样描述当前性能平台：

> We use a Rodrigues-compatible gem5 O3 RVV configuration as the primary performance baseline, with RV64GCV, VLEN=512, and a high-performance out-of-order core. This choice preserves comparability with prior RVV NTT work. Since this gem5 model is not calibrated to a specific RVV RTL implementation, we treat it as a performance model and separate it from PPA evaluation. Hardware cost must be evaluated with an RTL baseline or cited synthesis data.

中文口径：

> 当前 gem5 配置是为了对齐 Rodrigues RVV NTT/FHE 工作而采用的高性能 O3 RVV 仿真基线。它支持软件阶段的 cycle 对比和热点分析，但不能直接给出面积/功耗。若讨论 ISA 扩展，需要另行建立 RTL/综合层面的硬件基线。
