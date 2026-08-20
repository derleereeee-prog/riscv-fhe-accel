# Ara 源码、配置与构建状态

截至 2026-08-17，`external_repos/ara` 的 HEAD 是 `ab4158aeeb552a5b6f9aebed7fca0e51aa003534`，但工作树不是该 commit 的可复现实快照。

## 已修改的 tracked 文件

`Bender.yml`、`hardware/Makefile`、`hardware/include/ara_pkg.sv`、`hardware/src/ara_dispatcher.sv`、`hardware/src/cva6_accel_first_pass_decoder.sv`、`hardware/src/lane/simd_mul.sv`、`hardware/src/lane/vmfpu.sv`、`hardware/tb/ara_tb_verilator.sv`、`hardware/tb/verilator/ara_tb.cpp`。这些修改可能改变 RTL、计数器、编译和 testbench 行为，不能把当前 app 结果标成官方 Ara 原版结果。

## 未跟踪但可能属于本阶段

`config/1_lanes_512.mk`、`config/2_lanes_512.mk`、20 个阶段 `apps/fhe_*` 目录、`hardware/build/` 及 app 生成的 `.o`/`data.S`/ELF。它们已在 app manifest 中逐文件哈希，但源码—生成物—日志的历史绑定尚未完成。

## 明确混入的后续对象

`fhe_barrett_attribution`、`fhe_barrett_regonly`、`fhe_barrett_schedule_v2*`、`fhe_copy_schedule*`、`fhe_fastks_direct`、`fhe_g2_tail_proto`、`fhe_ntt_openfhe_n1024/n4096`、`fhe_operand_provenance_v4`、`fhe_roofline_*`、`fhe_vminu_microbench`，以及多个 `build_*`/closure trace 文件，均不自动纳入 07-07—12；它们需要后续阶段独立审计。

## 当前处理决定

所有上述对象先保持 `UNKNOWN_DO_NOT_DELETE`。整理时应先保存 `git diff`、子仓库 status、工具链版本、编译命令、ELF/生成物哈希，再做路径迁移；任何只移动文档而不更新其中绝对路径、相对链接、`make` 命令和结果路径的方案都不合格。
