# FHE RVV Baseline Comparison Table

> 审计注记（2026-08-17）：本表混合了 07-07—12 基线与 07-13/以后追加实验。阶段审计只采用 07-07—12 行；`FastKS-direct`、`Switch CRT basis` 等后续行不属于 Ara2 首阶段。以下证据链接已按当前文件名修正。

最后更新：2026-07-14

这是一张长期维护的总表。以后新增实验只更新这里，并在对应的分析报告中解释原因；不再为每次运行单独重复建立总览表。

## 统一口径

| 项目 | gem5 baseline | Ara2 baseline |
|---|---|---|
| 目标 | 高性能 O3 RVV 参数模型 | 未扩展 Ara2 RTL |
| RVV 配置 | VLEN=512；`simd_fus=2`；`simd_ldst=8`（另有 sensitivity） | `2_lanes_512` |
| scalar 口径 | no-V / scalar software binary | 部分 app 为同一 binary 内手写 scalar reference；需单独标注 |
| 计数 | gem5 `system.cpu.numCycles` 或 benchmark window | Ara software window 与 `hw-cycles` 分开记录 |
| 主要限制 | 不显式建模 Ara VLSU、VRF banking、lane/AXI、MASKU/提交路径 | Verilator 时间长；部分 workload 为 synthetic/smoke |

## 总表

说明：`—` 表示当前没有严格可比结果；`待补` 表示已确定需要补实验；speedup 优先使用各平台内部的 scalar→RVV 比值，不把 gem5 与 Ara 的绝对 cycle 直接混比。

| 层级 | Workload / kernel | 主要数据流 | Ara 参数 | Ara scalar | Ara RVV SW | Ara RVV HW | Ara speedup | gem5 RVV / speedup | 初步 bound | 当前结论 / 下一步 | 证据 |
|---|---|---|---|---:|---:|---:|---:|---|---|---|---|
| arithmetic | Barrett | unit-stride load + modular multiply/reduction + store | N=4096, q≈50b | 588006 | — | 83459 | 7.05x | 18482 / 6.57x | compute | Ara 绝对 RVV cycle 约为 gem5 4.5x；不是主要由 `simd_ldst` 数量造成 | [Ara report](../hardware_analysis/BARRETT.md) |
| arithmetic | NTT butterfly | butterfly arithmetic sanity check | N=4096 | — | — | — | 约3.07x | — | compute | 只能作为局部 sanity check，不代表完整 NTT | [analysis](../hardware_analysis/NTT_BFLY.md) |
| arithmetic | KL/Pease NTT | `vlse/vsse + vrgather + vmulh + stage swap` | N=256/1024, small-q | N=1024: 278969 / 264572 | N=1024: 117068 / 122516 | 220851 combined | N=1024 SW: 2.38x / 2.16x；combined HW约2.46x | N=4096: 15.10x default；8.02x `simd_ldst=1` | stride/gather + dependency | N=1024 correctness 已通过；仍需真实 OpenFHE twiddle/modulus | [Ara](../hardware_analysis/NTT_KL_PEASE_ARA_BASELINE.md), [gap](../hardware_analysis/GEM5_ARA_PARAMETER_GAP_RESEARCH.md) |
| arithmetic | ModAdd / ModSub | elementwise add/sub + store | N=4096 | — | — | — | 约5.28x | — | compute/streaming | 已被普通 RVV 覆盖，不是扩展主目标 | [analysis](../hardware_analysis/MODADD_DIRECT.md) |
| movement | Copy/layout | 8 arrays unit-stride load/store | N=4096 | 319835 | — | 104539 | 3.06x | — | streaming memory | 连续搬运仍受 VLSU/AXI/VRF 提交限制 | [gap](../hardware_analysis/GEM5_ARA_SPEEDUP_GAP_INVESTIGATION.md) |
| movement | Auto precompute | contiguous index + indexed load + store | N=4096, k=257 | 100455 | — | 26635 | 3.77x | Automorph N=4096: 35.1x default；9.8x `simd_ldst=1` | indexed/gather | gem5 默认 LSU 抽象会放大 speedup；需保持为 gap 对照，不作为扩展主目标 | [gap](../hardware_analysis/GEM5_ARA_SPEEDUP_GAP_INVESTIGATION.md) |
| keyswitch | FastKS inner | vector MAC / accumulation | N=4096, digits=3, towers=8 | — | — | — | 约6.05x | — | compute + reduction | raw MAC 形态对 Ara 友好；与 modular MAC 对照 | [synthesis](../../archives/phase/2026-07-07_to_07-12/ara2_baseline/ARA2_BENCH_SYNTHESIS_AND_EXTENSION_CANDIDATES.md) |
| keyswitch | Poly MAC direct | `acc += a*b mod q` | N=256, diags=1/4/16, q≈50b | 32596 / 123453 / 487063 | 7581 / 25896 / 100247 | 6147 / 24730 / 99053 | HW约5.30x / 4.99x / 4.92x | — | modular compute + dependency | correctness 全部通过；HW cycles 约按 diagonal 线性增长，支持 fused modular MAC 候选 | [analysis](../hardware_analysis/POLY_MAC_DIRECT.md) |
| keyswitch | FastKS-direct real dataflow | 两路 accumulator；digit/tower pointer mapping；per-digit writeback vs held-acc | N=4096 首轮；N=256 公平复跑；Ara N=1 mapping；OpenFHE真实 mapping `sizeQ=7,sizeQl=6,sizeQlP=9` | —（scalar oracle） | N=4096: 6150476 / 5343419；N=256: 388162 / 335490；mapping N=1: 7733 | N=4096: 5740111 / 5014890；N=256: 362321 / 314627；mapping: 7435 | N=256 公平HW降13.16%；Ara/OpenFHE mapping probe SUCCESS | — | cross-digit dataflow + modular reduction dependency | N=256 统一预计算 metadata 后两版本均 SUCCESS；真实 OpenFHE 非平凡 mapping 全系数 scalar probe SUCCESS；RVV 接入仍受 evaluation-domain modular arithmetic mismatch 阻塞 | [result](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/FASTKS_DIRECT_RESULTS_20260714.md)、[audit](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/OPENFHE_FASTKS_INTEGRATION_AUDIT.md) |
| keyswitch | ApproxModDown step | subtract + modular multiply/reduction | N=256, sizeQ=1/3/7 | 13433 / 40141 / 94133 | 7105 / 20747 / 48056 | 6731 / 20389 / 47705 | HW约1.996x / 1.969x / 1.973x | — | modular chain + memory | cycles 随 sizeQ 近似线性增长；三个 sizeQ 均 correctness 通过 | [analysis](../hardware_analysis/MODDOWN_STEP.md) |
| keyswitch | EvalRotate-like | automorph + copy + FastKS + ModDown | N=4096 | — | — | — | 约1.81x | profile: Precompute 36.1%, FastKS 29.3%, ModDown 27.4% | compound/dataflow | 当前最能连接真实 CKKS 主线；扩展候选聚焦 modular MAC / ModDown | [analysis](../hardware_analysis/EVALROTATE_LIKE.md) |
| workload | EvalMult(ct,pt)-like | NTT-like + modular MAC | smoke | — | — | — | 约6.23x | software/gem5 约2.93x | compute-heavy | 规则 arithmetic composite，普通 RVV 已有明显收益 | [analysis](../hardware_analysis/EVALMULT_PT_LIKE.md) |
| workload | EvalAdd-like | multi-tower elementwise add | smoke | — | — | — | 约5.44x | — | streaming compute | 不作为硬件扩展主目标 | [analysis](../hardware_analysis/EVALADD_LIKE.md) |
| workload | MatVec-like | rotations + modular MAC + add | light smoke | — | — | — | 约4.45x | software/gem5 约2.81x | mixed, compute-heavy | 已跑通但不是完整 OpenFHE；后续只用于 workload 连接 | [workload](../hardware_analysis/MATVEC_TFHE_WORKLOAD_LIKE.md) |
| workload | TFHE bootstrap-like | NTT-like + modular MAC + signed decomposition | light smoke | — | — | — | 约3.62x | — | mixed/dependency | 已跑通；SignedDecomp Ara 约1.47x，差异仍需解释 | [workload](../hardware_analysis/MATVEC_TFHE_WORKLOAD_LIKE.md) |
| TFHE | Signed decomposition | shifts/masks + scratch/state traffic | N=1024, digits=4 | — | — | — | 约1.47x | software/gem5 约9.11x | dependency/scratch | gem5/Ara gap 很大；暂不作为第一扩展方向 | [synthesis](../../archives/phase/2026-07-07_to_07-12/ara2_baseline/ARA2_BENCH_SYNTHESIS_AND_EXTENSION_CANDIDATES.md) |
| CRT | Switch CRT basis | basis switch + modular reduction + movement | N=128/1024, sizeQ=3, sizeP=2 | 182409 (N=128) | 22991 (N=128) | 22696 (N=128) | 约7.96x | — | dataflow + modular chain | 原失败由 Ara bare-metal `malloc/free` workspace 路径触发；静态 workspace 后 N=128 correctness 通过，默认 N=1024 binary 已切换到静态 workspace | [debug](../hardware_baseline/SWITCH_CRT_BASIS_DEBUG_20260713.md) |

## Gap 分析对照

| 假设 | 已有证据 | 当前判断 | 仍需补什么 |
|---|---|---|---|
| gem5 compute FU 数量放大 gap | Barrett `simd_fus=1` 只小幅变慢 | 不是主因 | 无需继续大范围 sweep |
| gem5 vector LSU 抽象放大 irregular-memory speedup | Automorph default→`simd_ldst=1`；NTT N=4096 default→`simd_ldst=1` | 对 stride/indexed/gather 明显成立 | 只需补必要 Ara 对应拆分 |
| Ara 真实 VLSU/VRF/MASKU/提交路径造成剩余 gap | Barrett 与 NTT 收紧 gem5 后仍比 Ara 快 | 很可能是结构性 gap | 必要时做计数/波形验证 |
| modular MAC 是 keyswitch 扩展候选 | `fastks_inner` vs `poly_mac_direct`；EvalRotate-like 低 speedup | 强候选 | Poly MAC scale/dataflow split |
| ModDown chain 是第二候选 | `moddown_step` 约1.99x；EvalRotate profile 27.4% | 强候选 | arithmetic/movement split |

## 待补实验登记

| 实验 ID | 实验 | 目的 | 状态 |
|---|---|---|---|
| E1 | Ara KL/Pease N=1024 | 观察规模摊薄和真实 Ara NTT 趋势 | 已完成，修复 inverse Stage A quotient 后 SUCCESS |
| E2 | Poly MAC N=256/1024/4096 | 确认规模趋势，避免单点 smoke 结论 | synthetic N=256 diagonal 扫描、真实 FastKS-direct N=4096 首轮和 metadata 公平 N=256 成对实验均完成；公平 N=256 HW 净降13.16%，不再重复 N=4096 |
| E3 | Poly MAC raw MAC vs modular MAC | 分离 multiply/accumulate 与 modular reduction 成本 | 第一轮 N=256 modular-product/add-only 已完成；held-acc 与反汇编进一步确认剩余成本仍包含完整 modular product/reduction 链 |
| E4 | ModDown sizeQ / N scale | 分离 tower 数量、元素规模和固定控制成本 | `N=256,sizeQ=1/3/7` 已完成且均 SUCCESS；cycles 近似随 sizeQ 线性增长 |
| E5 | ModDown arithmetic-only vs full layout | 分离 modular chain 与输入/输出 movement | 待做；需要轻量入口 |
| E6 | SwitchCRT correctness debug | 判断是否能纳入 workload baseline | 基础 correctness 已完成：N=1 与 N=128 静态 workspace 通过；默认 N=1024 待验证 |
