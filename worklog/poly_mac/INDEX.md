# Poly MAC 专题主索引

最后更新：2026-07-18

这是 Poly MAC 专题的唯一主索引。以后新增实验、文献、数据或结论时，先更新对应文件，再更新本索引；不依靠对话上下文追踪状态。

## 【最高优先级】实验流程

Ara 实验只使用项目固定流程：[ARA2_FHE_BASELINE_REPRO.md](../../hardware_baseline/ARA2_FHE_BASELINE_REPRO.md)。固定为 `2_lanes_512`、项目指定的 Linux-target Clang/sysroot、`apps` 先编译 ELF、`hardware` 再单独运行 Verilator；不采用 Ara README 默认 toolchain，不擅自更换 ABI/编译链。每次实验开始前必须先读该文档并确认 ELF 更新时间和编译退出状态。

## 1. 专题入口

| 内容 | 文件 |
|---|---|
| 专题计划 | [SCHEDULE.md](plans/SCHEDULE.md) |
| 专题说明 | [README.md](README.md) |
| 冻结 baseline 上下文 | [BASELINE_CONTEXT.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/BASELINE_CONTEXT.md) |
| 项目总计划 | [../schedule.md](../schedule.md) |
| 全项目 baseline 总表 | [../../report/hardware_baseline/BASELINE_COMPARISON_TABLE.md](../../report/hardware_baseline/BASELINE_COMPARISON_TABLE.md) |
| RVV 通用 dataflow 优化清单 | [../../hardware_baseline/RVV_DATAFLOW_OPTIMIZATION_CHECKLIST.md](../../hardware_baseline/RVV_DATAFLOW_OPTIMIZATION_CHECKLIST.md) |
| OpenFHE FastKS 接入审计 | [OPENFHE_FASTKS_INTEGRATION_AUDIT.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/OPENFHE_FASTKS_INTEGRATION_AUDIT.md) |

## 1.1 当前专题产出

| 文件 | 状态 | 用途 |
|---|---|---|
| [POLY_MAC_DEFINITION.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/POLY_MAC_DEFINITION.md) | 初版完成 | 定义 FastKS/Poly MAC 数据流及 RVV 映射 |
| [LITERATURE_TABLE.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/LITERATURE_TABLE.md) | 第一轮完成 | 记录 RVV、FHE accelerator 与 accumulation 相关工作 |
| [LITERATURE_THEMES.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/LITERATURE_THEMES.md) | 第一轮完成 | 归纳已有覆盖与可能空档 |
| [RELATED_WORK_GAP.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/RELATED_WORK_GAP.md) | 初版完成 | 记录差异、未证明事项和停止条件 |
| [POLY_MAC_COST_BREAKDOWN.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/POLY_MAC_COST_BREAKDOWN.md) | 第一版完成 | 记录现有 Ara 数据与替代解释 |
| [CONTROLLED_EXPERIMENT_DESIGN.md](plans/CONTROLLED_EXPERIMENT_DESIGN.md) | 已完成 | 规定下一轮受控实验矩阵与判定规则 |
| [POLY_MAC_BOUND_ANALYSIS.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/POLY_MAC_BOUND_ANALYSIS.md) | 第一版完成 | baseline/held-acc 成对实验与边界分析 |
| [POLY_MAC_INSTRUCTION_DEPENDENCY.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/POLY_MAC_INSTRUCTION_DEPENDENCY.md) | 已完成 | 编译后指令、hoist 项和 Barrett 依赖链核对 |
| [FASTKS_LAYOUT_MAPPING.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/FASTKS_LAYOUT_MAPPING.md) | 第一版完成 | 真实 OpenFHE digit/tower/two-accumulator 映射与风险 |
| [FASTKS_PARAMETER_PROBE.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/FASTKS_PARAMETER_PROBE.md) | 已完成 | 实际 N/digits/Q/P modulus 与 kernel 适用范围 |
| [REAL_MODULUS_VALIDATION.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/REAL_MODULUS_VALIDATION.md) | 已完成 | generalized Barrett 对真实 50/51/60-bit modulus 的验证 |
| [STAGE_CONCLUSIONS.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/STAGE_CONCLUSIONS.md) | 历史归档（不再直接编辑） | 按证据强度汇总已确认、提示和未证明结论；当前计划从 `worklog/poly_mac/plans/` 继续 |
| [FASTKS_DIRECT_EXPERIMENT_PLAN.md](plans/FASTKS_DIRECT_EXPERIMENT_PLAN.md) | 计划冻结 | 真实两路 FastKS-direct kernel 的公平对照、正确性和决策关卡 |
| [FASTKS_DIRECT_STATUS_20260713.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/FASTKS_DIRECT_STATUS_20260713.md) | 2026-07-13 状态 | N=256 bring-up 未形成仿真结果；held-acc 已编译待运行 |
| [FASTKS_DIRECT_RESULTS_20260714.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/FASTKS_DIRECT_RESULTS_20260714.md) | 2026-07-17 更新 | 公平 metadata 预计算后的 N=256 成对结果；SW/HW 分别节省 13.57%/13.16%，待 N=4096 |
| [GEM5_HELD_ACC_RESULTS_20260718.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/GEM5_HELD_ACC_RESULTS_20260718.md) | 2026-07-18 完成 | 现有 `bench_poly_mac` 的 gem5 单点 held-acc 对照；N=4096、K=64，correctness 通过 |
| [GEM5_ARA_DATAFLOW_RECONCILIATION_20260718.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/GEM5_ARA_DATAFLOW_RECONCILIATION_20260718.md) | 2026-07-18 完成 | 静态访存核算和 gem5 stats 共同确认 gem5 3.82× 主要来自重复 vector memory/dataflow 消除；与 Ara 13.16% 的差异仍需按模型边界解释 |
| [ARA_REMAINING_COST_STATIC_ANALYSIS_20260718.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/ARA_REMAINING_COST_STATIC_ANALYSIS_20260718.md) | 2026-07-18 阶段 2 完成 | 真实 FastKS dataflow、baseline/held/product-only ELF 反汇编、指令混合和 spill 核对 |
| [ARITHMETIC_LEAF_EVIDENCE_20260718.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/ARITHMETIC_LEAF_EVIDENCE_20260718.md) | 2026-07-18 阶段 2 完成 | 整理 raw MAC、modular product、modular add-only、full MAC 的已有 Ara 证据和解释边界 |
| [EXTENSION_CANDIDATES.md](plans/EXTENSION_CANDIDATES.md) | 2026-07-18 初版 | 按真实 held baseline 筛选 lane-local Barrett、correction、accumulator 和 metadata 候选 |
| [FASTKS_MODDOWN_CANDIDATE_MAPPING_20260718.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/FASTKS_MODDOWN_CANDIDATE_MAPPING_20260718.md) | 2026-07-18 初版 | 将候选 A/B 映射到真实 FastKS 与 ModDown 的 Barrett 指令链，记录 operation 上界和归因限制 |
| [CYCLE_UPPER_BOUND_MODEL_20260718.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/CYCLE_UPPER_BOUND_MODEL_20260718.md) | 2026-07-18 初版 | 用 Ara 真实 cycles/product 和 Amdahl profile 计算候选 A/B 的 direct-kernel 与 workload 上界 |
| [DEPENDENCY_CLASSIFICATION_20260718.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/DEPENDENCY_CLASSIFICATION_20260718.md) | 2026-07-18 初版 | 对 FastKS/ModDown ELF 做 multiplier、shift/or、correction、memory/setup 依赖分类 |
| [CANDIDATE_A_INTERFACE_SKETCH_20260718.md](plans/CANDIDATE_A_INTERFACE_SKETCH_20260718.md) | 2026-07-18 初版 | 设计 G1/G2/G3 融合粒度、vector×vector/vector×scalar 接口和状态语义 |
| [CANDIDATE_A_PRE_RTL_AUDIT_20260718.md](plans/CANDIDATE_A_PRE_RTL_AUDIT_20260718.md) | 2026-07-18 初版 | 审计 G1/G2/G3 的实际指令覆盖、状态、encoding 和 RTL 顺序 |
| [g2_barrett_tail/](g2_barrett_tail/) | 2026-07-23 q-state smoke PASS | G2 Barrett tail：固定 q 与可变 q-state full-system correctness PASS；尚未形成 FastKS/ModDown workload 结论 |
| [REAL_FASTKS_CONTROLLED_EXPERIMENT_DESIGN_20260718.md](plans/REAL_FASTKS_CONTROLLED_EXPERIMENT_DESIGN_20260718.md) | 2026-07-18 完成首轮 | N=256 真实 FastKS arithmetic/dataflow 诊断矩阵；held/product/add 三组均 SUCCESS |

当前执行状态：统一预计算 metadata 后的 `N=256` baseline/held-acc 成对实验已完成且均 SUCCESS，HW 节省 `13.1635%`；Ara smoke 和真实 OpenFHE `sizeQ=7,sizeQl=6,sizeQlP=9` raw-pointer mapping probe 均 SUCCESS。真实 OpenFHE RVV 注入因 60-bit tower 超出当前 Barrett 路径而暂不继续；mapping 结论已足够，RVV 性能仍以 Ara direct kernel 为准。结合此前 `N=4096` 首轮方向一致的结果，不再重复公平 `N=4096`。

真实 FastKS 受控矩阵也已完成：`N=256,digits=3,outTowers=10` 的 held full/product-only/add-only 分别为 `314,627/318,538/81,305 HW cycles`，均 SUCCESS。held full 与 product-only 仅差 `1.24%`，支持 product/reduction 是 held baseline 后最强的剩余成本候选；该差值不是严格 stage 占比。

随后完成了 held-full/product-only 的独立 ELF 反汇编：held-full 函数静态为 127 条指令、68 条 vector 指令，product-only 为 117 条指令、56 条 vector 指令；两者均保留 10 条 `vmul*` 和完整 Barrett 主链。held-full 额外包含 modular accumulation 的 add/mask，product-only 则在动态 digit 循环中进行 scratch product writeback。因此这组静态结果解释了为什么不能把 1.24% 直接当成 product/reduction 周期占比。

held-acc 成对矩阵也已完成：`diags=1` 慢 6.81%，`diags=4/16` 分别节省 11.71%/16.32% HW cycles。原始日志见 [held_acc_20260713_214004](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/logs/held_acc_20260713_214004/)。

gem5 单点对照已完成：`N=4096,K=64,q≈50 bit`，per-diagonal writeback 为 `1,507,466` cycles，held-acc 为 `394,461` cycles，下降 `73.8%`，两者 correctness 均 OK。该结果是 gem5 kernel-level dataflow 证据，不是 OpenFHE 端到端结果，也不能直接替代 Ara 周期数。

## 2. 之前的软件工作

| 主题 | 内容 | 原始位置 |
|---|---|---|
| CKKS workload | MatVec、EvalRotate、EvalMult(ct,pt)、EvalAdd | [legacy software reports](../../report/legacy_software/) |
| EvalRotate profile | PrecomputeCore、FastKSCoreExt、ApproxModDown、NTT、SwitchCRT、data movement | [KEITCHAIN profile](../../report/hardware_baseline/REPORT_2026-07_KEITCHAIN_MATVEC_GEM5_CHECK.md) |
| FastKS / keyswitch | FastKSCoreExt modular MAC 和 keyswitch dataflow | [Poly MAC analysis](../../report/hardware_analysis/POLY_MAC_DIRECT.md) |
| CRT basis switch | ApproxSwitchCRTBasis 软件 RVV 注入和历史 profile | [Switch CRT RVV](../../decomp/SWITCH_CRT_BASIS_RVV.md) |
| modular arithmetic | Barrett、Shoup/Barrett reduction、128-bit intermediate | [decomp](../../decomp/) |

## 3. 已跑过的相关测试

### Ara2

| 测试 | 数据/结果 | 用途 | 证据 |
|---|---|---|---|
| `fhe_fastks_inner` | raw MAC，Ara speedup 约 6.05x | raw MAC 对照 | [synthesis](../../archives/phase/2026-07-07_to_07-12/ara2_baseline/ARA2_BENCH_SYNTHESIS_AND_EXTENSION_CANDIDATES.md) |
| `fhe_poly_mac_direct` | `N=256,diags=1/4/16`；HW speedup 5.30x/4.99x/4.92x；均 SUCCESS | modular MAC diagonal 对照 | [analysis](../../report/hardware_analysis/POLY_MAC_DIRECT.md)、[logs](../../hardware_baseline/logs/poly_mac_diags_parallel_20260713_193610/) |
| `fhe_evalrotate_like` | speedup 约 1.81x | Poly MAC 与 keyswitch 组合关系 | [analysis](../../report/hardware_analysis/EVALROTATE_LIKE.md) |
| `fhe_matvec_like` | light workload-like speedup 约 4.45x | Poly MAC 在 MatVec-like 中的组合关系 | [workload](../../report/hardware_analysis/MATVEC_TFHE_WORKLOAD_LIKE.md) |
| `fhe_evalmult_pt_like` | speedup 约 6.23x | compute-heavy 对照 | [analysis](../../report/hardware_analysis/EVALMULT_PT_LIKE.md) |
| `fhe_moddown_step` | `N=256,sizeQ=1/3/7`；HW speedup 2.00x/1.97x/1.97x；均 SUCCESS | modular chain 对照 | [analysis](../../report/hardware_analysis/MODDOWN_STEP.md)、[logs](../../hardware_baseline/logs/ntt_fix_moddown_20260713_194527/) |
| `bench_poly_mac` gem5 held-acc | `N=4096,K=64,q≈50bit`；RVV `1,507,466→394,461` cycles，correctness OK | 对照标准 RVV dataflow reuse | [结果](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/GEM5_HELD_ACC_RESULTS_20260718.md)、[日志](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/logs/gem5_poly_mac_20260718_quick/run_escalated.log) |

### gem5 / gap 对照

| 分析 | 结果 | 用途 | 证据 |
|---|---|---|---|
| Barrett sensitivity | `simd_fus=1` 仅小幅影响；`simd_ldst=1` 基本不影响 | 排除简单 FU/LSU 数量解释 | [gap investigation](../../report/hardware_analysis/GEM5_ARA_SPEEDUP_GAP_INVESTIGATION.md) |
| Automorph sensitivity | `simd_ldst=8 → 1` 后 speedup 约 35x → 9.8x | 说明 irregular memory 会被 gem5 抽象放大 | [gap investigation](../../report/hardware_analysis/GEM5_ARA_SPEEDUP_GAP_INVESTIGATION.md) |
| KL/Pease NTT sensitivity | N=4096 收紧 `simd_ldst` 后 RVV cycles 增加约 1.88x | 说明 stride/gather 是 NTT gap 的一部分 | [parameter gap](../../report/hardware_analysis/GEM5_ARA_PARAMETER_GAP_RESEARCH.md) |
| EvalRotate profile | Precompute 36.1%、FastKS 29.3%、ModDown 27.4% | 将 Poly MAC 放回 keyswitch 组合中 | [profile](../../report/hardware_baseline/REPORT_2026-07_KEITCHAIN_MATVEC_GEM5_CHECK.md) |

## 4. 当前数据

固定 Poly MAC：`2_lanes_512`、`N=256`、`q≈50bit`、`reps=1`。

| diags | scalar cycles | RVV SW cycles | RVV HW cycles | scalar/HW speedup | correctness |
|---:|---:|---:|---:|---:|---|
| 1 | 32596 | 7581 | 6147 | 5.30x | SUCCESS |
| 4 | 123453 | 25896 | 24730 | 4.99x | SUCCESS |
| 16 | 487063 | 100247 | 99053 | 4.92x | SUCCESS |

当前数据支持：HW cycles 随 diagonal 数量近似线性增长，约 6.2k cycles/diagonal。它不能单独证明 modular reduction 是唯一瓶颈。

真实 FastKS-direct 对照：

| dataflow | N/digits/towers | RVV SW cycles | Ara HW cycles | correctness |
|---|---|---:|---:|---|
| per-digit writeback | 4096/3/10 | 6,150,476 | 5,740,111 | SUCCESS |
| held-acc/tower-outer | 4096/3/10 | 5,343,419 | 5,014,890 | SUCCESS |

held-acc 路径相对 per-digit writeback 观测到 12.6343% HW cycle 降幅。该数字同时包含 cross-digit dataflow reuse 和 reduction 参数计算外提：baseline 在计时区内按 digit×tower 计算 30 次参数，held 按 tower 计算 10 次。方向性证据有效，但纯 dataflow 收益必须在两边统一预计算参数后重测，也不能单独归因于 VRF 或某一类访存。

## 5. 当前结论状态

### 已有支持的结论

- Poly MAC 是值得研究的候选，因为它直接对应 FastKSCoreExt 的 modular accumulation 形态；
- raw MAC 到 modular MAC 存在额外 reduction/dataflow 成本；
- diagonal 增加时，Poly MAC 工作量和 cycles 近似线性增长；
- held-acc 证明原始实现有 11.71%–16.32% 的多-diagonal dataflow reuse 空间；
- held-acc 边际成本与独立 modular-product 成本接近，product/reduction 是当前最强的剩余成本候选，但不是已证明的唯一瓶颈；
- 真实 FastKS-direct 的两路 accumulator × 3 digits × 10 towers 观测到 12.63% 合并降幅；它支持 locality 优化在真实形态仍有作用，但精确的纯 dataflow 收益尚待公平重跑；
- generalized RVV Barrett 已正确覆盖已探测到的 50/51/60-bit FastKS modulus；
- Poly MAC 不能脱离 keyswitch 的 layout、memory 和 dependency 单独解释 EvalRotate 全部成本；
- 后续扩展应优先考虑 RVV lane-local datapath/dataflow fusion，而不是大面积专用 accelerator。

### 尚未证明

- modular product/reduction 在真实 FastKS-direct 中的严格周期占比；
- product-only 与 held-full 由于访存/算术口径不同，不能据周期差直接得到严格 product/reduction 占比；
- `sizeQl<sizeQ` 时更复杂 Q/P evaluation-key 映射的完整 correctness 覆盖；
- Poly MAC 是否比 ApproxModDown 更值得优先扩展；
- Ara 中 VRF、VLSU、lane dependency、multiply/reduction 各占多少；
- 软件调度或数据布局是否还能替代新增硬件；
- fused instruction 的面积、时序和复用性是否优于微架构优化。
- 真实 FastKS-direct 收益如何转移到完整 OpenFHE EvalRotate 的端到端 Amdahl 效果。

### 当前阶段性结论

统一 metadata 后的 N=256 公平实验确认 held-acc/tower-outer 相对 per-digit writeback 的 Ara HW 净收益为 13.1635%；gem5 单点同一 dataflow 对照观察到 73.8% cycle 降幅。两者共同支持“原始 writeback 数据流包含可由标准 RVV 软件消除的跨-digit 重复成本”，但幅度差异本身说明 gem5 结果不能直接外推到 Ara。随后真实 FastKS arithmetic 矩阵显示 held-full 与 product-only 仅差 1.24%，add-only 仅占 held-full 的 25.8%，因此 product/reduction 是 held baseline 后最强的剩余成本候选；这个差值不是严格 stage 占比，也不等价于完整 EvalRotate 加速。

## 6. 文件和代码位置

| 类型 | 位置 |
|---|---|
| Poly MAC RVV kernel | [pmul/poly_mac_rvv.c](../../pmul/poly_mac_rvv.c)、[pmul/poly_mac_rvv.h](../../pmul/poly_mac_rvv.h) |
| Ara Poly MAC app | [fhe_poly_mac_direct](../../external_repos/ara/apps/fhe_poly_mac_direct/) |
| Ara raw FastKS app | [fhe_fastks_inner](../../external_repos/ara/apps/fhe_fastks_inner/) |
| Ara workload-like app | [fhe_evalrotate_like](../../external_repos/ara/apps/fhe_evalrotate_like/)、[fhe_matvec_like](../../external_repos/ara/apps/fhe_matvec_like/) |
| gem5 model | [gem5-model](../../gem5-model/) |
| Ara baseline scripts | [hardware_baseline/scripts](../../hardware_baseline/scripts/) |
| Ara logs | [hardware_baseline/logs](../../hardware_baseline/logs/) |

## 7. 更新规则

每次 Poly MAC 有新进展时：

1. 保存原始日志；
2. 在专题分析文件中记录参数、口径、结果、限制；
3. 更新本 `INDEX.md`；
4. 同步检查并更新 `report/hardware_baseline/BASELINE_COMPARISON_TABLE.md`；
5. 同步更新 `worklog/schedule.md` 和专题 `SCHEDULE.md`；
6. 任何结果未完成、加载失败或仅为 smoke 的状态，都要明确写入表格，不能留在对话里。
