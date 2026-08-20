# 2026-07-13—2026-07-18 Poly-MAC/FastKS 数据流专题审计

审计日期：2026-08-17。范围是 Poly-MAC/FastKS 从 synthetic held-acc、真实形态 direct kernel、metadata 公平复跑、OpenFHE layout probe、gem5 对照到 07-18 受控算术矩阵和候选决策的完整链条。2026-07-23 开始的 `g2_barrett_tail` 明确排除。

## 证据规模

- `research/poly_mac/`（排除 `g2_barrett_tail`）：31 个报告/设计文件、100 个日志文件、2 个脚本、1 个测试文件；逐文件哈希见 [manifest](../../analysis/poly_mac_0713_0718_manifest_2026-08-17.tsv)。
- 原始日志结果字段抽取见 [result extract](../../analysis/poly_mac_0713_0718_result_extract_2026-08-17.tsv)：30 个 counter+success，5 个 failed/mismatch，51 个不完整或无性能 counter。
- 真实 FastKS-direct 运行依赖 `external_repos/ara/apps/bin/fhe_fastks_direct` 及其若干临时变体 ELF；当前源码/ELF 在 Ara dirty tree 中，历史绑定全部先按 UNKNOWN 处理。

## 结论边界

用户给出的 `5,740,111 → 5,014,890`、12.6343% 和 correctness SUCCESS 是真实 N=4096 direct-kernel 首轮结果，证据成立；但它包含 baseline 计时区内重复计算 reduction metadata 与 held 路径外提 metadata 的混合收益，不能写成纯 accumulator 保留收益。随后 07-17 统一 metadata 的 N=256 成对结果为 `362,321 → 314,627`，下降 13.1635%，更接近纯 dataflow 对照，但仍是 direct-kernel bring-up，不是完整 OpenFHE/EvalRotate。

阶段最终结论是：标准 RVV loop/dataflow 已消除主要跨-diagonal 读写浪费；held baseline 之后最强剩余候选是 Barrett product/reduction dependency。隐藏 accumulator 不是充分的硬件创新点。真实 OpenFHE mapping 的 scalar probe 成功，但 RVV 注入在 60-bit modulus 边界失败，不能把 direct-kernel 结果升级为端到端 OpenFHE RVV 结果。

完整时间线、结果分层、迁移矩阵见本目录其余文件。
命令/环境见 [command_and_environment_audit.md](command_and_environment_audit.md)；Ara app/ELF/RTL 当前绑定见 [source_and_binary_binding.md](source_and_binary_binding.md) 及 [external binding manifest](../../analysis/poly_mac_0713_0718_external_binding_2026-08-17.tsv)。
