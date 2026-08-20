# 第一阶段完成性审计（仅指“分析/标记完成”，不指迁移完成）

审计范围：用户指定的 2026-05-21～06-17 软件阶段，及为解释其编译、安装、数据、结果所必需的当前 project-folder 资产。没有移动、删除、覆盖、重建或复跑 gem5。

|要求|当前证据|判定|
|---|---|---|
|不按目录名猜测 05-21～06-17 受控对象|`c317bdb_manifest_2026-08-15.tsv`，504 historical paths，含 mode/blob/size/current state|完成|
|覆盖初始化、NTT、Automorph、Barrett/Poly-MAC、CRT/SignedDecomp、OpenFHE 接入、MatVec/TFHE、gem5/结果/报告|8 个模块/环境清单 + 时间线；每一历史模块树均有逐路径记录|完成|
|把早期污染数字与纠正数字分开|`results_interpretation_verified.md`、污染 header diff、purescalar archive symbol evidence|完成；不宣称本次复跑|
|找出并标记当前不在历史 snapshot 的有关对象|`phase_related_non_git_filesystem_manifest_2026-08-15.tsv`，1,310 行 / 633,412,203 B，全部 `UNKNOWN_DO_NOT_DELETE`|完成（限定所列 phase roots）|
|覆盖独立 OpenFHE 源工作树，而不是把它遗漏为根仓库 ignored|`openfhe_development_manifest_2026-08-15.tsv`，645 行；source/build pairing inventory|完成|
|保全大型原始输入与 archive 字节身份|`primary_data_and_archive_sha256_2026-08-15.txt`，25 项，已 `sha256sum -c` 全部通过|完成|
|识别未来移动时必须同步的命令、文档和 source references|142 条冻结 source→reference edge，见 `c317bdb_path_references_2026-08-15.tsv`|完成|
|在证据不足时不删除|所有未闭合对象标 `UNKNOWN_DO_NOT_DELETE`；未执行破坏操作|完成|
|给出“准备移到哪里”|依据 142 个引用、绝对 CMake prefix、dirty active source 和未闭合 binaries，所有第一阶段实施对象均为**原位保留**；仅审计索引位于 `worklog/rebuild/...`|完成：当前唯一证据支持的决定|

## 已验证的生成/完整性检查

四个 frozen manifest 均重新生成后逐字节相等：504-path Git、142-edge relocation reference、1,310-object root non-Git、645-object OpenFHE source。主数据/archive checksum 文件的 25 项均验证 `OK`。

## 明确未做、且不应伪装为已做的事项

- 没有在旧 toolchain/gem5 上重编译或复跑历史数字；
- 没有将当前 `bin/`、`m5out/`、build directory 映射到 06-17 的特定命令；
- 没有移动项目实现、安装 prefix、数据或报告；
- 没有开始 07 月 Ara 阶段。

这些不是本阶段分析缺漏，而是下一步“执行迁移/重建验证”需要独立授权和完整验证的门槛。

