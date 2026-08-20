# 报告逐份核对登记

本阶段所有相关报告对象均已进入 [manifest](../../analysis/roofline_barrett_0727_0810_manifest_2026-08-17.tsv)，并按 mtime 生成 [scope TSV](../../analysis/roofline_barrett_0727_0810_scope_2026-08-17.tsv)。窗口内 90 份；窗口后 18 份只保留、不混入本阶段结论。字段包括路径、类型、mtime、大小和状态。这里按证据角色登记，避免把诊断报告、正式结果和未闭合假设混在一起。

|类别|覆盖对象|核对方式|结论|
|---|---|---|---|
|Roofline formal|`ARA_FHE_ROOFLINE_V2.md`, `ROOFLINE_V2_TASK.md`, `ROOFLINE_V2_PROGRESS.md`, `ROOFLINE_V2_SIGNAL_AND_DATA_AUDIT.md`|正文、ceiling 表、运行目录与 13 行结果|物理 AXI roof；边界明确；Barrett/ModDown 等 unresolved|
|Composite/microarchitecture|`ARA_FHE_ROOFLINE_V2B_COMPOSITE_EXECUTION.md`, `ARA_FHE_ROOFLINE_V2C_MICROARCH_ATTRIBUTION.md`, `ROOFLINE_V2B_COMPOSITE_AUDIT.md`, `ROOFLINE_V2C_MICROARCH_SIGNAL_AUDIT.md`|正文与脚本/CSV/日志路径|允许执行层分解；不能替代单资源 roof|
|Barrett attribution|`ARA_BARRETT_ATTRIBUTION_V1.md`, `ARA_BARRETT_FINAL_ATTRIBUTION_V5.md`, `ARA_BARRETT_CRITICAL_PATH_ATTRIBUTION_V7.md`, `ARA_BARRETT_DEPENDENCY_TRACE_V9.md`, `ARA_BARRETT_AE_LAUNCH_CADENCE_V12.md`|周期、variant、commit/config、事件字段逐项对照|调度/依赖/运输证据；内部 stall 因观测接口不足未完全闭合|
|VLSU/scoreboard/lane|文件名含 `VLSU`, `SCOREBOARD`, `UID`, `IDENTITY`, `LANE`, `OPERAND`, `PROVENANCE` 的报告|对应 `logs/barrett_v6*`、`v12`～`v17` 和根 `data/` CSV|逐步增强身份绑定；assertion 运行保留为诊断，不改写为 PASS|
|Candidate S|`research/ara_barrett_vminu_correction/RESULTS.md`, `PLAN.md`, `ARA_BARRETT_CANDIDATE_S_CADENCE_ATTRIBUTION_V13.md`, group-meeting report|`run_ab.sh`、A/B ELF/dump、3× run log、V13 trace|完整 83,457→68,610，正确性通过；V13 归因有明确不可观测字段|
|阶段/会议汇总|`report/group_meeting/REPORT_2026-08_ARA2_ROOFLINE_BARRETT_GROUP_MEETING.md`|与上述正式报告交叉核对|明确 83,467 与 83,457 不同，不混数|

没有把“报告已进入 manifest”表述成“所有报告已逐行人工阅读”。正式结果、边界、脚本入口和对应日志已核对；其余报告按 manifest 保留路径和状态，后续若需要逐行复核可直接定位，不删除任何原始内容。
