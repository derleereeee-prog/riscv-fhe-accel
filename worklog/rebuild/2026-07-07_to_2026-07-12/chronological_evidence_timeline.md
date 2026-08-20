# 时间顺序与证据链

## 07-07：Ara2 bring-up 起点

目标是未扩展 Ara2、2 lanes（随后统一到 `2_lanes_512`）的可运行 RTL。证据：[REPORT_2026-07_ARA2_BRINGUP_STATUS.md](../../../report/hardware_baseline/REPORT_2026-07_ARA2_BRINGUP_STATUS.md)、[REPORT_2026-07_ARA2_HELLO_WORLD_BASELINE.md](../../../report/hardware_baseline/REPORT_2026-07_ARA2_HELLO_WORLD_BASELINE.md)。hello world 只证明 flow/tohost，`hw-cycles=0` 不是性能数据。

## 07-08：计数口径与 gem5 对齐

[ARA2_CYCLE_COUNTING_METHOD.md](../../../hardware_baseline/ARA2_CYCLE_COUNTING_METHOD.md) 区分 app `cycle`、testbench `Executed cycles`、`[hw-cycles]`；后者是 kernel baseline 主数字。[ARA2_GEM5_BASELINE_ALIGNMENT.md](../../../hardware_baseline/ARA2_GEM5_BASELINE_ALIGNMENT.md) 固定 gem5 用于 workload/候选筛选，Ara 用于未扩展 RTL before 数字。官方 dotproduct 只验证计数 flow。

## 07-09：首批 FHE-like 微核

`ara_small_*`、`ara_seq_*`、`ara_evalrotate_*` 日志覆盖 Barrett、NTT butterfly、automorphism precomp、copy/layout、ModDown、ModAdd、decomp、FastKS、Poly-MAC、EvalAdd/Mult/Rotate-like 等。成功记录与失败/超时记录必须并存；重任务日志不能被小 smoke 结果替代。EvalRotate N=4096 的有效窗口为 scalar 3,221,141、RVV 1,779,288、hw 1,622,455；heavy3 DPI 崩溃不是结果。

## 07-10：逐算子报告与综合

`report/hardware_analysis/` 中的 Barrett、NTT_BFLY、AUTO_PRECOMP、COPY_LAYOUT、MODDOWN_STEP、MODADD_DIRECT、SIGNED_DECOMP_DIRECT、FASTKS_INNER、POLY_MAC_DIRECT、EVAL*、MATVEC/TFHE 报告形成组件证据。主结论是规则 modular arithmetic 和 fused modular MAC 更适合作为后续方向；composite workload 只能叫 like，不等同 OpenFHE 端到端。

## 07-11：full NTT 纠错与同算法路径

`fhe_ntt_full` 的 DIT/GS 算法与软件/gem5 KL/Pease 不同，见 [FULL_NTT_INVALID_ATTEMPT.md](../../../report/hardware_analysis/FULL_NTT_INVALID_ATTEMPT.md)，即使 unsigned smoke 成功也标 `INVALID_ALGORITHM_BASELINE`。随后 `fhe_ntt_kl_pease` 的 N=64/256 smoke 与软件同算法，属于 `VALID_SMOKE_OR_COMPONENT`，尚非 N=1024/4096 最终 baseline。

## 07-12：gem5 sensitivity 与 split

`results/gem5_sensitivity_20260711/`、`...20260712/` 固化 `simd_ldst`/`simd_fus` 对 Barrett、Automorph、KL/Pease NTT 的影响。[BASELINE_SPLIT_EXPERIMENTS_20260712.md](../../../report/hardware_baseline/BASELINE_SPLIT_EXPERIMENTS_20260712.md) 的主体属于本阶段；其中标为 2026-07-13 的 Poly-MAC/ModDown 追加实验必须单独排除。

## 阶段结论

Ara 与 gem5 的绝对周期/加速比不可直接等同。`simd_ldst` 可解释部分 gather/stride gap，但 Ara 的 VLSU、VRF、MASKU、依赖提交节奏仍未被 gem5 完整建模。正确决策是先做软件数据流/布局优化，再决定是否需要硬件扩展。
