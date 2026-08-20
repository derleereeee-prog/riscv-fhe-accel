# Poly MAC 专题任务计划

日期：2026-07-13
状态：阶段 A/B 初版完成；阶段 C 的真实 FastKS-direct 公平 N=256 对照完成；gem5 held-acc 单点对照完成；Ara 剩余周期拆解和 N=256 真实受控矩阵已完成；当前进入 product/reduction 候选收敛阶段

## 1. 任务目标

本任务只研究一个问题：

> 在 FHE keyswitch / FastKSCoreExt 中，`acc += a*b mod q` 这类 Poly MAC 是否值得做一个 RVV-based、非大面积的硬件/ISA 扩展？

最终需要回答：

1. Poly MAC 在真实 FHE workload 中到底占多少；
2. 当前 RVV 已经覆盖了什么，剩下的瓶颈是什么；
3. Ara RTL 上的成本来自 arithmetic、reduction、memory，还是 dependency/dataflow；
4. 是否存在一个小面积、lane-local、可复用 RVV datapath 的扩展点；
5. 这个扩展相对于普通 RVV 指令和已有 FHE accelerator 的新意在哪里。

## 2. 明确边界

### 必须遵守

- 方向必须是 RVV-based，而不是另起一个大面积 FHE accelerator；
- 优先考虑 lane-local arithmetic / reduction / dataflow fusion；
- 尽量复用现有 RVV vector register、lane、load/store 和控制路径；
- 扩展必须直接服务 `acc += a*b mod q` 及其在 FastKS 中的真实使用形态；
- 先完成文献和 baseline 分析，再决定是否改 RTL 或设计新指令。

### 暂不纳入

- 大容量专用 SRAM 或完整 keyswitch accelerator；
- 独立 NTT accelerator；
- 单独的 automorphism/gather 专用单元；
- 只针对一个 benchmark 的固定功能 datapath；
- 在没有证据前直接确定 opcode、位宽或 pipeline 结构。

## 3. 已冻结的上下文

本专题开始后，其他任务作为只读 baseline，不在本专题中反复重跑：

- Ara 配置：`2_lanes_512`，未扩展 RVV baseline；
- gem5：VLEN=512，O3 RVV baseline及 `simd_fus/simd_ldst` sensitivity；
- `poly_mac_direct`：`N=256, diags=1/4/16` 均 correctness 通过；
- `fastks_inner`：raw MAC 约 6.05x；
- `poly_mac_direct`：modular MAC HW speedup 约 5.30x / 4.99x / 4.92x；
- `evalrotate_like`：组合 workload speedup 约 1.81x；
- 软件 EvalRotate profile：FastKSCoreExt 约 29.3%；
- 现有报告总表：`report/hardware_baseline/BASELINE_COMPARISON_TABLE.md`；
- gap 分析：`report/hardware_analysis/GEM5_ARA_PARAMETER_GAP_RESEARCH.md`。

这些数据只作为起点，不直接等价于“已经证明 Poly MAC 是唯一瓶颈”。

## 4. 阶段安排

### 阶段 A：定义研究对象

目标：把 Poly MAC 从宽泛的“乘加”定义成可分析的数据流。

需要明确：

- raw MAC：`acc += a*b`；
- modular MAC：`acc += (a*b mod q)`；
- Shoup/Barrett reduction 的具体步骤；
- accumulator 是 64-bit、128-bit 还是拆分表示；
- `a/b/acc/q/precon` 分别来自哪个存储层级；
- FastKSCoreExt 中的循环层次、diagonal、digit、tower 和复用关系。

产出：

- `POLY_MAC_DEFINITION.md`
- scalar / RVV / Ara 数据流与指令映射已写入 `POLY_MAC_DEFINITION.md`

### 阶段 B：文献调研

按以下主题建立文献表，不先假设扩展形式：

- RVV modular multiplication / widening multiply / high-low multiply；
- vector fused multiply-accumulate 与 modular reduction；
- FHE keyswitch / relinearization / key-switch inner product；
- FHE NTT 与 modular arithmetic datapath；
- RVV-based FHE acceleration；
- 小面积 custom instruction / datapath fusion；
- 专用 FHE accelerator 中的 MAC/reduction 机制，用于比较面积和功能边界。

每篇文献至少记录：

- workload 和参数；
- scalar/vector/专用硬件平台；
- modular multiplication/reduction 如何实现；
- 是否融合 MAC、reduction、load 或 accumulator；
- 面积、频率、cycle、能耗信息；
- 是否改变 ISA；
- 与本项目 RVV/Ara baseline 的差异。

产出：

- `LITERATURE_TABLE.md`
- `LITERATURE_THEMES.md`
- `RELATED_WORK_GAP.md`

第一轮文献暂时结论：RVV 已覆盖普通乘法高/低位和 `vmacc`，所以候选必须落在 modular reduction、accumulation locality 或 VRF/dataflow 上；FHE 专用 accelerator 的高收益通常同时依赖大并行度和存储系统，不能直接作为小面积 RVV 扩展的收益证明。

### 阶段 C：现有 RVV 与 Ara 成本拆解

目标：判断瓶颈到底是哪一段，避免把所有成本都归到 modular reduction。

至少拆成：

1. load / store；
2. low/high product；
3. quotient estimation；
4. modular correction；
5. accumulator dependency；
6. vector register / lane movement；
7. loop/control 与 diagonal/tower 复用。

对照方法：

- raw MAC vs modular MAC；
- 单 diagonal vs 多 diagonal；
- 单 tower / 多 tower；
- software window vs Ara hardware window；
- gem5 默认 RVV vs 收紧后的 memory/compute 参数。

产出：

- `POLY_MAC_COST_BREAKDOWN.md`
- `POLY_MAC_BOUND_ANALYSIS.md`
- held-acc 在 `diags=4/16` 分别降低 11.71%/16.32% HW cycles；收益属于跨-diagonal dataflow reuse，尚不能单独归因于 VRF

受控实验矩阵、modular-product / modular-add-only、held-acc 对照、反汇编核对和真实 modulus 验证均已完成。综合判断见 `../../archives/phase/2026-07-13_to_07-18/poly_mac/STAGE_CONCLUSIONS.md`。

当前不再扩大 synthetic diagonal 扫描，也不再重复公平 N=4096。两路 accumulator × 3 digits × Q/P 可变 modulus 的 FastKS-direct kernel 已完成首轮验证，公平 N=256 已确认净 dataflow 收益；接下来验证结论能否转移到 OpenFHE。

该任务的冻结实施计划见 `FASTKS_DIRECT_EXPERIMENT_PLAN.md`。执行顺序为：容量/接口审计 → scalar 与 per-digit baseline → held-acc → 反汇编核对 → `N=4096` Ara 主实验 → 决策；`N=256` 只作为 correctness bring-up。

2026-07-13 执行状态见 `FASTKS_DIRECT_STATUS_20260713.md`；其中首次 N=4096 加载失败和 `Simulation running` 的历史判断已由 2026-07-14 retry 结果澄清。

2026-07-14：`N=256` held-acc correctness SUCCESS；`N=4096` per-digit baseline 与 held-acc 均 correctness SUCCESS。观测 HW cycles 从 `5,740,111` 降至 `5,014,890`（12.6343%），但计时区内 baseline 比 held 多做 20 次 `mu/shift` 参数计算，因此这是 dataflow reuse 与参数计算外提的合并收益，不能作为纯 held-acc 数字。下一步先把每个 tower 的 reduction 参数统一预计算并成对重跑，再做 `sizeQl<sizeQ` 映射 correctness、OpenFHE raw-pointer 注入和端到端 Amdahl 分析；暂不进入 RTL/ISA。

2026-07-17：按项目固定流程完成 metadata 公平复跑的 `N=256,digits=3,towers=10` 成对实验；baseline `362,321 HW`、held-acc `314,627 HW`，均 SUCCESS，净 HW 降幅 `13.1635%`。另完成 `N=1,sizeQ=7,sizeQl=5,sizeP=3` 非平凡 mapping smoke，held-acc `7,435 HW`，SUCCESS。结合此前 N=4096 首轮同方向结果，不再重复公平 N=4096；规模复跑关卡关闭，转入结论收敛和 OpenFHE 接入评估。旧 LLVM compatibility/系统 Clang 替代结果仍不纳入数据。

2026-07-18：按项目 gem5 流程完成现有 `bench_poly_mac` 的单点 held-acc 对照：`N=4096,K=64,q≈50bit,BENCH_REPS=1`。per-diagonal writeback `1,507,466` cycles，held-acc `394,461` cycles，均 correctness OK，下降 `73.8%`。这是标准 RVV kernel-level dataflow 证据，不是完整 OpenFHE 端到端结果；与 Ara 公平实验的 `13.1635%` 幅度差异需作为 gem5/Ara gap 分析的一部分。

同日完成代码、反汇编和独立 `m5out` 核对：两条路径的 modular arithmetic 次数相同；per-digit 每个 chunk 为 256 条 vector memory 指令，held-acc 为 67 条，理论访存减少 73.83%，与 gem5 cycle 降幅几乎重合。统计的 vector load/store 总数与静态计数按 2 倍内部操作口径一致，确认该 gem5 case 的收益主要来自重复 vector memory/dataflow 消除。详见 `GEM5_ARA_DATAFLOW_RECONCILIATION_20260718.md`。

### Ara 剩余周期拆解计划（2026-07-18 冻结）

目标不是立即设计 RTL，而是回答：held-acc 已经消除软件 dataflow 重复后，Ara 上剩余周期究竟来自 modular product/reduction、modular add、vector memory/VRF/VLSU，还是 dependency/control。

#### 阶段 1：冻结拆解口径

统一以下条件：相同输入、相同 `q/mu/shift` metadata、相同 MAC 数量、相同 `2_lanes_512` 配置和相同计时窗口。成本分为：

1. modular product / Barrett reduction；
2. modular add / correction；
3. vector load/store、VRF/VLSU；
4. loop、dependency、控制和调用边界。

任何混入参数预计算、初始化、输出清零或不同算法循环次数的结果，不用于瓶颈归因。

#### 阶段 2：静态指令与 dataflow 核对

对真实 FastKS-direct 的 per-digit 与 held-acc 统计并核对：

- vector load/store 数量；
- low/high product、shift、compare、masked subtract；
- `q/mu` broadcast 是否重复；
- accumulator 是否跨 digit 保留在 vector register；
- 是否发生 vector register spill。

该阶段先做静态分析，不启动新的大规模 Ara 仿真。

#### 阶段 3：已有 leaf kernel 的受控对照

复用已有 raw MAC、modular product、modular MAC 和 FastKS-direct 结果，建立：

```text
raw MAC → modular product/reduction → modular MAC → held-acc FastKS dataflow
```

分别估计 arithmetic/reduction 增量、软件 dataflow 可消除部分以及 held-acc 后的剩余成本。不得把单个 leaf kernel 直接等同于完整 FastKS 或 EvalRotate。

#### 阶段 4：必要的 Ara 实验

只有阶段 1–3 的口径和静态证据通过后，才按以下顺序运行：

1. 已有 `N=256` 真实形态作为统计方法验证；
2. 必要时运行 `N=4096` per-digit/held-acc 成对实验；
3. 如周期仍无法解释，再考虑 targeted waveform/RTL event 证据。

大任务不设置人为 timeout；不修改 RTL，不引入新 ISA，不把未完成运行写入结果表。

#### 阶段 5：gem5/Ara 对齐

将两套模型的 kernel cycles、vector load/store、vector arithmetic、cache/memory statistics 和指令总数并列，解释 gem5 `3.82x` 与 Ara `13.16%` 的幅度差异。明确哪些是 gem5 抽象造成的访存收益放大，哪些是 Ara 的 VRF/VLSU/依赖路径行为。

#### 决策门槛

只有当 held-acc 已消除主要 software dataflow 成本，而 Ara 仍显示 modular product/reduction 在真实 FastKS 中占据稳定且软件无法继续消除的剩余成本，才进入 lane-local modular product/reduction 小面积扩展评估。否则将 held-acc 固定为软件 baseline，暂不做 Poly MAC RTL/ISA 扩展。

2026-07-18：一次误启动的 `N=4096` Ara 仿真已在产生结果前停止，不计入实验数据；临时 `instret` 代码已撤回。后续严格按本计划先分析、后决定是否运行。

2026-07-18：完成阶段 1 静态核对，见 `ARA_REMAINING_COST_STATIC_ANALYSIS_20260718.md`。真实 FastKS 每个 tower/chunk 的 product/reduction 数量保持 `6` 不变，vector memory 从 per-digit 的 `24` 降至 held-acc 的 `13`；理论减少 `45.83%`，但不能直接外推为 Ara cycle 收益。下一步整理已有 raw MAC、modular product、modular add-only 结果，暂不启动新的 `N=4096` 仿真。

2026-07-18：完成 baseline/held 两个独立 ELF 的最终反汇编核对，见 `ARA_REMAINING_COST_STATIC_ANALYSIS_20260718.md`。确认 held 的两路 accumulator、`cj`、`q/mu` 驻留进入 ELF，且没有 vector spill；两路 Barrett product/reduction 主链均完整保留。阶段 1/2 静态与 leaf 证据关卡完成，下一步设计最小真实 FastKS 受控实验，不直接启动新的 `N=4096` 仿真。

2026-07-18：完成并冻结 `REAL_FASTKS_CONTROLLED_EXPERIMENT_DESIGN_20260718.md`。矩阵包含 held full、held raw-product、held product-only、held add-only，并明确 correctness、计时边界、判定规则和停止条件。当前只完成设计，不修改 kernel，不启动仿真；即使开始运行，也先限定 `N=256`，不直接运行新的 `N=4096`。

2026-07-18：N=256 的 held-full / product-only / add-only 诊断矩阵全部完成且 SUCCESS。held-full `314,627 HW`，product-only `318,538 HW`，add-only `81,305 HW`；held full 与 product-only 仅差 `1.24%`，支持真实 held baseline 的剩余成本主要跟随 product/reduction 主链，但不把该差值解释成严格 stage 占比。日志目录：`logs/real_fastks_controlled_20260718/`。
2026-07-18：按固定 Ara 编译流程完成 held-full/product-only 独立 ELF 与 dump。函数静态计数为 `127/68` 与 `117/56`（总指令/vector 指令），两者均保留完整 Barrett 主链；结果写入 `ARA_REMAINING_COST_STATIC_ANALYSIS_20260718.md`。下一步进入 lane-local product/reduction 候选筛选，不重复 N=4096 仿真。

2026-07-18：建立 `EXTENSION_CANDIDATES.md`。当前排序为 lane-local Barrett product/reduction fusion > correction fusion >> hidden accumulator > metadata cache；排序仅代表研究优先级，下一步按 FastKS/ModDown 的可删除指令、依赖边、复用性和面积上界继续筛选。
2026-07-18：完成 `FASTKS_MODDOWN_CANDIDATE_MAPPING_20260718.md`。确认 FastKS 与 ModDown 共用 16-operation Barrett reduction chain，但 FastKS 还有两路 modular accumulation，ModDown 还有 diff/borrow 前处理；operation 数只作上界，不能直接换算 Ara cycles。下一步建立 cycle upper-bound 与依赖链模型。
2026-07-18：完成 `CYCLE_UPPER_BOUND_MODEL_20260718.md`。以 held FastKS `20.48 cycles/product` 和 ModDown `26.62 cycles/coefficient` 为锚点；根据最终 ELF，FastKS correction-only 上界约减少 19.5%，ModDown 因 `vmnot` 实际为 6 条 correction instruction，上界约减少 22.5%，Amdahl 后完整 workload 约减少 5.7%/6.2%。完整 Barrett fusion 的数学上界更高，但仍受 29.3%/27.4% profile 占比限制。下一步做现有 dump 的依赖类别统计，不直接进入 RTL。
2026-07-18：完成 `DEPENDENCY_CLASSIFICATION_20260718.md`。确认 `x1 → q_est → correction` 是保留的跨 VFU 依赖链；Ara multiplier latency=1 和多 VFU 并行意味着静态 operation 不能直接换算 cycles。下一步设计最小 candidate-A interface sketch，暂不改 RTL。
2026-07-18：完成 `CANDIDATE_A_INTERFACE_SKETCH_20260718.md`。建议最小原型为 `vbarrett.cfg + vbarrett.vv + vbarrett.vx`，暂不融合 accumulator/MAC；进入 RTL 前仍需完成 G1/G2/G3 cycle、状态、encoding、复用性和 correctness 关卡。
2026-07-18：完成 `CANDIDATE_A_PRE_RTL_AUDIT_20260718.md`。G2（qest×q + remainder + correction）在 FastKS/ModDown 之间共享度高、状态小、归因清晰，暂定为第一 prototype；G3 只保留为后续上界，不先进入 RTL。

2026-07-23：建立独立子目录 `g2_barrett_tail/`，完成 G2 语义、scalar oracle 和 Ara 插入点审计。随后完成 Prototype A arithmetic module、Ara custom0/MFPU RTL 接入和 `2_lanes_512` Verilator build；修复 dispatcher response handshake 与 MFPU 操作数方向后，custom0 app 按固定流程完成 full-system correctness smoke（`[hw-cycles]: 2450`，Core Test PASS）。该结果只证明 Prototype A 接入链路，不外推 FastKS/ModDown workload speedup。详见该目录的 `RTL_CHANGELOG.md`。

2026-07-23：G2 子任务新增 q-state Prototype B；使用不同于 reset fallback 的 q 完成 `VBARRETT_CFG` → `VBARRETT_TAIL` full-system correctness PASS（`[hw-cycles]: 2878`）。该结果只证明可变 q 的 prototype 接入，不外推 workload speedup。

2026-07-18：受控矩阵关卡关闭。N=256 与已有 N=4096 held 的 cycles/product 接近，product/reduction 归因已有静态、leaf 和真实 FastKS 三重证据支持。后续不再重复新的 N=4096 诊断，也暂不实现 raw-product 变体；转入 held baseline 上的 lane-local product/reduction 候选、文献差异和 Amdahl 分析。

host-side OpenFHE FastKS raw-pointer/layout harness 已完成：真实 level-changing case 得到 `sizeQ=7,sizeQl=6,sizeQlP=9`，全系数 scalar probe SUCCESS。OpenFHE RVV 注入因 60-bit modulus width 边界暂不继续；mapping 关卡关闭，Ara direct-kernel 结果作为 RVV 性能证据，当前回到主线结论收敛。

工作流边界：Ara 侧只运行项目自定义的 bare-metal FHE-like direct kernel，使用 scalar oracle 做 correctness 和 Ara RTL 做 cycle；不运行完整 OpenFHE，也不要求 Ara ELF 直接链接 OpenFHE。
- 更新总 baseline 表中的 Poly MAC 行，但不复制整张总表。

### 阶段 D：候选扩展空间

只评估小面积、RVV-compatible 的候选，不立即实现：

- lane-local fused modular MAC；
- low/high product 与 modular correction 的融合；
- 面向 128-bit intermediate 的轻量 accumulator/reduction 支持；
- 复用现有 vector register 的 accumulator locality；
- 仅减少中间 VRF 往返或 dependency chain 的微架构改动。

每个候选必须回答：

- 它消除哪几条现有指令或哪段依赖；
- 是否需要新增大状态；
- 是否需要新 load/store 语义；
- 是否适用于 FastKS、ModDown 或其他 FHE workload；
- 面积和控制复杂度为什么仍属于“小面积扩展”；
- 普通 RVV、软件重排或编译器优化为什么不能完全替代它。

产出：

- `EXTENSION_CANDIDATES.md`
- 候选对比表：收益、面积、复用性、风险、已有工作覆盖度。

### 阶段 E：选择一个主方向

选择标准：

- 有 workload-level 证据，而不只是 microbenchmark 证据；
- 有 Ara/gem5 gap 或硬件路径证据；
- 有文献差异点；
- 不依赖大面积专用存储或完整 accelerator；
- 能在 RVV lane/datapath 内表达；
- 能设计可验证的 prototype 或 cycle-level evaluation。

只有满足这些条件后，才进入 RTL/ISA prototype。

## 5. 当前不做的事情

- 不重复已经完成的 Poly MAC diags 扫描；
- 不把已有 speedup 直接写成“唯一瓶颈”或“必然值得做扩展”；
- 不先拍脑袋定义 custom opcode；
- 不把 raw MAC 的结果直接等同于 modular MAC；
- 不把 Ara synthetic benchmark 直接等同于完整 OpenFHE FastKS；
- 不在文献调研完成前扩大实验范围。

## 6. 完成标准

本专题在以下条件全部满足后，才算完成 baseline/方向选择阶段：

- Poly MAC 的算法、数据流和 RVV mapping 已定义；
- 关键相关工作已分类并完成差异矩阵；
- 现有 Ara/gem5 成本有替代解释和边界说明；
- 至少两个小面积 RVV-based 候选完成比较；
- 选出一个主方向，或有证据证明当前不应做 Poly MAC 扩展；
- 形成一份可以支撑后续 RTL/ISA prototype 的研究问题说明。

## 7. 判断原则

任何确定性结论都必须同时检查：数据趋势、替代解释、对照实验、适用范围和反例。只有经过多角度论证并能够说服自己，才能把结论写入报告或作为扩展设计依据。
