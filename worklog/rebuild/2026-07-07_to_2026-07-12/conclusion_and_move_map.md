# 结论、状态与整理去向

全量逐文件去向矩阵：[ara2_0707_0712_move_matrix_2026-08-17.tsv](../../analysis/ara2_0707_0712_move_matrix_2026-08-17.tsv)。矩阵只提出目标和前置条件，不执行未经验证的移动。

## 可引用结论

- Barrett：Ara hw 约 83.5k、scalar 约 588k，约 7.05x；规则算术 baseline。
- NTT butterfly：约 3.07x，只代表 butterfly，不代表完整 NTT。
- Auto precomp：约 3.76x；真实 gather 成本明显高于 gem5 理想模型。
- ModDown：约 1.99x；是 keyswitch/ApproxModDown 组件证据。
- FastKS inner / Poly-MAC：约 6.05x / 4.86x，支持 fused modular MAC 候选，但不是完整 EvalRotate。
- EvalAdd/Mult/Rotate-like、MatVec-like、TFHE-like：分别是合成 workload，不能改写成 OpenFHE 端到端结论。
- SignedDecomp：约 1.47x，与 gem5/software 约 9x 口径不一致，差异未闭合。
- `fhe_ntt_full`：算法不一致，永久保留失败记录，不进入 NTT baseline。
- 总判断：先优化软件数据流/布局；gem5 与 Ara 只做各自平台内部比较。

## 整理动作（本轮只登记，不移动）

| 对象 | 建议去向 | 前置条件 |
|---|---|---|
| 本目录审计、时间线、manifest | `worklog/rebuild/2026-07-07_to_2026-07-12/` | 已冻结，可继续补证据 |
| 阶段方法/分析 Markdown | `archive/2026-07-07_to_2026-07-12/` | 逐个修正相对链接、命令和源路径后 |
| gem5 stats/config/citations | `archive/.../results/` | 与日志及 binary checksum 建立映射后 |
| Ara app 源码 | 暂留 `external_repos/ara/apps/` | dirty tree 快照、重编译、重仿真验证后 |
| `data.S`、`.o`、ELF、Verilator build | `ARCHIVE_SNAPSHOT_REQUIRED` | 先记录生成命令/工具链/哈希；禁止清理 |
| 07-13 及以后目录 | 单独后续阶段 | 不得并入本阶段 |
| 无法证明历史归属的文件 | 原位 + `UNKNOWN_DO_NOT_DELETE` | 证据闭合前不得移动/删除 |

## 明确排除

`hardware_baseline/logs/*20260713*`、07-13 报告追加段、Ara 中后续 `fhe_*` 扩展（schedule/roofline/openfhe_n* 等）不属于本阶段；只能在下一阶段索引中交叉引用。
