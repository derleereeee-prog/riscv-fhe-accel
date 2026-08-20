# 迁移前依赖审计：历史命令、源位置与文档位置

这不是移动计划。它回答“若以后按时间整理，哪些引用必须同步更新/验证”。扫描对象是 `c317bdb` 的文本路径，冻结结果为 `c317bdb_path_references_2026-08-15.tsv`；该文件有 **142** 条 source→reference 边，生成器为 `extract_c317bdb_path_references.sh`。

## 已量化的受影响对象

|被引用位置类别|历史文本边数|主要来源|迁移门槛|
|---|---:|---|---|
|`openfhe-install*` / `openfhe-development`|65 / 25|benchmark Makefile、报告、验证指南、OpenFHE config|绝对前缀、库、源码树不能先移动；必须重配/重建并复核符号与基线|
|`gem5-model`|16|benchmark/automorph/pmul Makefile、报告|配置路径及模型版本与结果绑定；先冻结模型 blob 和运行命令|
|kernel build output (`ntt`/`pmul`/`automorph`/`decomp`)|29|主要为 benchmark Makefile|目标 `.o` 的链接顺序和 scalar/RVV 选择必须逐 target 更新并重新链接|
|`ntt-rvv.h` 相对 include/link|3|污染备份与安装 header|符号链接/相对 include 必须按新相对路径重算；不能文字替换后假定有效|

引用数较高的源依次是 `benchmark/Makefile`（30）、`pmul/PROGRESS_NOTE.md`（14）、`keyswitch_mul_rvv_plan.md`（11）、05-25 报告（10）、`VERIFICATION_GUIDE.md`（8）。这意味着“先把报告挪走、以后再改命令”不可接受：命令、源码、安装前缀、结果证据是同一链。

## 已确认的历史编译关系

- Automorph、NTT、PMUL 使用 RISC-V clang `--target=riscv64-linux-gnu`、`-march=rv64gcv`、`lp64d`、静态链接；各自 Makefile 把产物放在自己的 `bin/`。
- decomp historical Makefile 指向 `openfhe-install`，编译 override `.o`；benchmark historical Makefile 则区分 `openfhe-install-clang18` scalar 与 `openfhe-install` RVV，并链接 NTT/Barrett/ModAdd/Automorph/Decomp objects。
- benchmark 的 MatVec 数据生成由 qemu 完成，gem5 只运行 load/measurement；这条跨工具链命令必须作为整体迁移验证。

## 当前状态与禁止动作

所有 10 个历史顶层依赖位置目前仍存在：`openfhe-install`、`openfhe-install-clang18`、`openfhe-install-purescalar`、`openfhe-development`、`gem5-model`、`ntt`、`pmul`、`automorph`、`decomp`、`benchmark`。存在不等于内容或构建结果仍等价；此前 manifest 已显示若干源码/Makefile 已变。

因此第一阶段的拟议位置是 **原位保留**。只有将来为每条冻结边指定新目标、更新其源文件/报告、在隔离工作树完成 CMake/Make 重配、重新链接并通过 verification checks 后，才可以产生“可移动”条目。证据不足者始终 `UNKNOWN_DO_NOT_DELETE`。

