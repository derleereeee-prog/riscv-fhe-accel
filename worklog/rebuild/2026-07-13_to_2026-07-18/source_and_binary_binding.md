# 源码/ELF/RTL 绑定审计

## 当前可见对象

阶段日志引用过以下 ELF 名称：`fhe_fastks_direct`、`fhe_fastks_direct_fair_baseline_n256_correct`、`fhe_fastks_direct_fair_held_n256_correct`、`fhe_fastks_direct_mapping_sizeql3_n256_correct`、以及 held/product-only/add-only 独立 ELF。当前 Ara `apps/` 顶层只可见 `fhe_fastks_direct/` 源目录，目录及其源码 mtime 已晚于 07-18；这些历史 ELF 目前不在对应源码目录中。

因此不能用当前 `fhe_fastks_direct` 源码或当前 `apps/bin/fhe_fastks_direct` 反推 07-14/17 的历史构建。日志中的 preload 路径、编译 warning 和结果数值保留为直接证据，但源码/ELF 关系标记 `UNKNOWN_DO_NOT_DELETE`。

## RTL 影响

阶段结果依赖 `hardware/tb/verilator/ara_tb.cpp` 将 L2 映射从 1 MiB 扩到 32 MiB，以加载 N=4096 working set；当前该文件仍是 dirty tracked modification。结果不能标成“未修改官方 Ara RTL”而必须标记为项目 testbench 变体。

## 处理规则

- 不删除日志中的 ELF/dump（若存在）；它们是比当前源码更直接的历史构建证据。
- 不覆盖当前 `apps/fhe_fastks_direct` 或 `apps/bin/*` 来“恢复”历史版本。
- 若未来需要重建，只在隔离目录输出新 ELF，并记录源码树哈希、Ara HEAD、dirty diff 哈希、config、编译命令和新 ELF SHA-256；新结果不得覆盖 07-14/17 数字。
