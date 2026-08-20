# 项目工作索引

本索引按实验发生时间组织；每个阶段的实体文件、证据、状态和迁移矩阵必须从对应目录进入。`UNKNOWN_DO_NOT_DELETE` 不是完成状态，表示证据不足时禁止清理。

| 时间阶段 | 当前入口 | 状态 |
|---|---|---|
| 2026-05-21—06-17：项目初始化、OpenFHE/RVV 接入、基线修正 | [阶段重建目录](rebuild/2026-05-21_to_2026-06-17/README.md) | 已完成首轮审计；历史 scalar 污染已标注 |
| 2026-07-07—07-12：Ara2 未扩展硬件基线 | [阶段重建目录](rebuild/2026-07-07_to_2026-07-12/README.md) | 全量清单、日志抽取、绑定审计、命令审计和逐文件去向矩阵已建立；生成物绑定仍按 UNKNOWN 处理 |
| 2026-07-13—07-18：Poly-MAC/FastKS 数据流专题 | [阶段重建目录](rebuild/2026-07-13_to_2026-07-18/README.md) | 已建立 31 报告、100 日志的 manifest，完成真实 direct、fair metadata、OpenFHE mapping、gem5 和受控算术矩阵的证据分层 |
| 2026-07-27—08-10：Roofline 与 Barrett 闭环 | [阶段重建目录](rebuild/2026-07-27_to_2026-08-10/README.md) | 范围内 90 报告、1,504 运行资产、270 数据/图、118 脚本和 1 生成二进制；窗口后对象单列保留；完成结果抽取、源码/命令绑定、Roofline 边界与 Candidate S 交叉核对 |
| 2026-08-15：NTT、ModDown、MAC 收敛批次 | [阶段重建目录](rebuild/2026-08-15_ntt_moddown_mac/README.md) | 已核对 NTT ILP/closeout/dependency、ModDown A1/A2、MAC M0/M1；结果、源码绑定、命令和去向矩阵已建立 |

当前阶段机器清单：

- [app manifest](analysis/ara2_0707_0712_app_manifest_2026-08-17.tsv)
- [filesystem manifest](analysis/ara2_0707_0712_filesystem_manifest_2026-08-17.tsv)
- [binding audit](analysis/ara2_0707_0712_binding_audit_2026-08-17.tsv)
- [raw log result extract](analysis/ara2_0707_0712_log_result_extract_2026-08-17.tsv)
- [move matrix](analysis/ara2_0707_0712_move_matrix_2026-08-17.tsv)

07-13—07-18 清单：

- [poly-MAC manifest](analysis/poly_mac_0713_0718_manifest_2026-08-17.tsv)
- [poly-MAC raw result extract](analysis/poly_mac_0713_0718_result_extract_2026-08-17.tsv)

07-27—08-10 清单：

- [Roofline/Barrett manifest](analysis/roofline_barrett_0727_0810_manifest_2026-08-17.tsv)
- [Roofline/Barrett raw result extract](analysis/roofline_barrett_0727_0810_results_2026-08-17.tsv)
- [report inventory](rebuild/2026-07-27_to_2026-08-10/REPORT_INVENTORY.md)
- [source binding](rebuild/2026-07-27_to_2026-08-10/SOURCE_BINDING.md)
- [move matrix](rebuild/2026-07-27_to_2026-08-10/MOVE_MATRIX.md)

08-15 收敛批次清单：

- [NTT/ModDown/MAC manifest](analysis/0815_ntt_moddown_mac_manifest_2026-08-17.tsv)
- [原始周期与状态抽取](analysis/0815_ntt_moddown_mac_results_2026-08-17.tsv)
- [报告清单](rebuild/2026-08-15_ntt_moddown_mac/REPORT_INVENTORY.md)
- [源码绑定](rebuild/2026-08-15_ntt_moddown_mac/SOURCE_BINDING.md)
- [去向矩阵](rebuild/2026-08-15_ntt_moddown_mac/MOVE_MATRIX.md)
