# 命令与环境审计

## 已核对的命令入口

- synthetic Poly-MAC scripts：`research/poly_mac/scripts/run_held_acc_matrix.sh` 和 `run_real_modulus_correctness.sh`，固定 `config=2_lanes_512`，使用系统 clang + RISC-V Linux sysroot，在 `external_repos/ara/apps` 编译 `fhe_poly_mac_direct`，再在 `external_repos/ara/hardware` 调 `make simv`。
- 脚本显式使用 `/usr/bin/llvm-objdump-18`、`/usr/bin/riscv64-linux-gnu-strip`；这两个路径当前存在。此前通用复现文档使用 `/usr/lib/llvm-18/bin/*`，两个路径都存在但不是同一字符串，历史命令必须按日志原样保留。
- gem5 held 结果使用 `/home/derleere/gem5.opt`、`gem5-model/main.py` 和 `pmul/bin/bench_poly_mac_gem5_quick`；可执行文件当前存在，但 binary/config/源码历史绑定尚未冻结。

## 当前路径状态

`external_repos/ara/apps/fhe_poly_mac_direct` 当前可见，源码 mtime 为 07-13；`apps/bin/fhe_poly_mac_direct` mtime 为 07-13。`fhe_fastks_direct` 当前源目录 mtime 已晚至 07-23，不能替代 07-14/17 direct 实验使用的历史源码。所有 direct FastKS ELF 绑定仍为 UNKNOWN。

## 重要环境差异

阶段日志持续记录 Makefile 找不到 `questa-2021.3`，但 Verilator flow 成功完成；该 warning 不等于 Ara 仿真失败。N=4096 direct 结果依赖 `ara_tb.cpp` 的 32 MiB L2 映射修改；这不是干净上游 Ara 配置，归档时必须与对应 Verilator build 一起保存。

## 迁移要求

迁移报告/日志后，所有 `logs/...` 相对链接、绝对 ELF preload 路径、编译器路径、`config=2_lanes_512`、`FHE_MODE` 和 metadata 计时边界必须同步更新。未完成前报告实体保持原位，生成物不覆盖。
