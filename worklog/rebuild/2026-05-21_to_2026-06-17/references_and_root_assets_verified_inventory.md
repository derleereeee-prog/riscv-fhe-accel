# 研究依据与根目录资产：逐文件核对（`c317bdb`）

本页覆盖第一阶段的三个文献笔记和根目录的项目治理/构建资产。结论仅限历史快照 `c317bdb` 与当前路径的存在性、blob 比对；不授权移动或删除。

## `reference-paper/`（3/3 当前内容与历史 blob 相同）

|历史路径|blob|作用|处置|
|---|---|---|---|
|`Ref tches2025 ntt rvv.md`|`1ccc751d…`|KL/Pease、RVV NTT 和 OpenFHE 接入的技术依据|`HISTORICAL_REFERENCE_KEEP`|
|`Ref pegasus fhe scheme switching.md`|`ebe78716…`|Scheme switching、repacking/MatVec 的算法依据|`HISTORICAL_REFERENCE_KEEP`|
|`Ref chameleon gpu fhe switching.md`|`bf4dbbea…`|GPU scheme-switching、LUT/repacking 的对照依据|`HISTORICAL_REFERENCE_KEEP`|

三份均为研究笔记而非原始论文 PDF；它们不能单独证明实验数字，但能解释当时任务选择。因此保留原路径，后续若迁移应当建立新旧路径映射和正文链接检查。

## 根目录资产（逐项）

|历史路径|当前快照比对|证据角色|状态|
|---|---|---|---|
|`research-plan-V0.1.md`|`SAME_CONTENT`|总体研究目标、CKKS/TFHE/MatVec 范围|`KEEP_IN_PLACE`|
|`TODOlist.md`|`SAME_CONTENT`|分阶段任务、算法路径选择及交付物约束|`KEEP_IN_PLACE`|
|`keyswitch_mul_rvv_plan.md`|`SAME_CONTENT`|KeySwitch→Poly→NativeVector→Barrett 注入调用链和 64-bit 约束|`KEEP_IN_PLACE`|
|`barrett.patch`|`SAME_CONTENT`|`mubintvecnat.h` 的 RVV Barrett 注入 patch|`KEEP_IN_PLACE`|
|`riscv64-toolchain.cmake`|`SAME_CONTENT`|clang `riscv64-linux-gnu`、`rv64gcv`/`lp64d`、sysroot/link 约束|`KEEP_IN_PLACE`|
|`.gitignore`|`CHANGED_CONTENT`|历史工作树忽略规则|`UNKNOWN_DO_NOT_DELETE`|
|`协作.md`|`MISSING_FROM_CURRENT_TREE`|项目治理：逐阶段报告、模块隔离、怀疑未经复核的结论|`UNKNOWN_DO_NOT_DELETE`；先从 Git 恢复或建立正式迁移映射，不能判作垃圾|

## 编译与路径同步约束

历史 toolchain 直接指定 `clang`/`clang++` 的 RISC-V target；安装树配置又硬编码项目绝对路径。故未来把这些文件移入按时间归档目录之前，至少要逐项闭合：CMake `toolchain` 引用、Makefile 的 `GEM5CFG`、OpenFHE config prefix、报告中的可复制命令、以及 `openfhe-install-purescalar/include/.../ntt-rvv.h` 的相对符号链接。未完成这些检查前，本表所有条目均不构成迁移许可。

