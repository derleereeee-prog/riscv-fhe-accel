# 2026-07-07—2026-07-12 Ara2 未扩展硬件基线审计

审计日期：2026-08-17。本文档只覆盖 Ara2 未扩展 RTL 基线阶段；07-13 及以后目录不纳入本阶段结论。

## 边界与证据规则

- 阶段证据根：`hardware_baseline/`、`report/hardware_baseline/`、`report/hardware_analysis/`、`results/pre_extension_baseline_2026_07/`、`results/gem5_sensitivity_20260711/`、`results/gem5_sensitivity_20260712/`、`external_repos/ara/apps/fhe_*`。
- Ara 子仓库当前不是干净 checkout：HEAD 为 `ab4158aeeb552a5b6f9aebed7fca0e51aa003534`，且有修改过的 RTL/构建文件和大量未跟踪应用。因此当前路径不能被误写成“历史版本已闭合”。源码、ELF、`.o`、`data.S`、日志和构建产物全部先标 `UNKNOWN_DO_NOT_DELETE`。
- 根仓库只有 2026-07-18 的汇总提交，不能用 Git 提交日期替代 07-07—12 的发生日期；本阶段时间线使用报告日期、日志目录名、日志内容和文件元数据交叉核对。
- 综合报告列出 16 个主类；按 07-09—12 的 `run_fhe_*.log` 实际可追溯到 20 个 app（包含 `*_gem5_like`、`fhe_auto_2d`、`fhe_switch_crt_basis_direct` 等变体）。

## 清点结果

- 20 个 Ara app 目录，124 个文件，见 [ara2_0707_0712_app_manifest_2026-08-17.tsv](../../analysis/ara2_0707_0712_app_manifest_2026-08-17.tsv)。
- 07-09—12 的 Ara 日志目录：19 个阶段目录；另有 4 个 07-13 目录，明确排除。
- gem5：4 个 pre-extension 基线日志目录（automorph、barrett、NTT smoke/主运行）及 6 个 07-11/12 sensitivity 结果目录。
- 阶段报告清单：26 个报告/分析 Markdown；其中 `GEM5_ARA_PARAMETER_GAP_RESEARCH.md` 无显式日期，但内容与 sensitivity 链相连，暂按 UNKNOWN 保留。
- 07-08 的 bring-up、计数口径和 gem5/Ara 对齐文档是方法证据；07-10/11 的分析报告是结果解释；07-12 的 split 文档含有 07-13 追加段，追加段不得回填本阶段。

## 状态标签

`VALID_BASELINE` 仅表示该次运行成功且口径适合其声明范围；`VALID_SMOKE_OR_COMPONENT` 表示可用但不是端到端结论；`INVALID_ALGORITHM_BASELINE` 表示运行成功也不能进入目标基线；`FAILED_OR_INCOMPLETE` 表示只保留失败证据；`UNKNOWN_DO_NOT_DELETE` 表示尚未完成历史版本/依赖闭合，禁止删除或移动。

## 建议整理方向

历史 Markdown、脚本和结果可在完成链接/命令校验后移入本阶段归档目录；Ara app 源码及其生成文件需先按当前 dirty tree 做快照，再验证编译/仿真命令，不能直接移动。任何无法证明独立性的对象均保持 `UNKNOWN_DO_NOT_DELETE`。

详细时间线见 [chronological_evidence_timeline.md](chronological_evidence_timeline.md)，结果与移动判定见 [conclusion_and_move_map.md](conclusion_and_move_map.md)。
命令、工具链和路径现状见 [command_and_path_audit_2026-08-17.md](command_and_path_audit_2026-08-17.md)。
日志—ELF—源码绑定见 [binding_audit_interpretation.md](binding_audit_interpretation.md) 及其机器清单。
报告逐组状态见 [report_inventory.md](report_inventory.md)。
