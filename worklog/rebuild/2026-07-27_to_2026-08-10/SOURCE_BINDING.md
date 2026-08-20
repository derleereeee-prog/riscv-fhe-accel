# 源码、构建、运行绑定审计

## Candidate S A/B

|层|证据位置|已确认|
|---|---|---|
|算法源|`external_repos/ara/apps/fhe_barrett/kernel/barrett.c`|`BARRETT_CORRECTION_VMINU` 分支确实为两次 `vsub`+`vminu`；否则为两次比较+masked `vsub`|
|register-only 源|`external_repos/ara/apps/fhe_barrett_regonly/main.c`|`REG_STREAMS`、`REG_STAGE` 与 correction 宏均进入编译路径|
|构建入口|`research/ara_barrett_vminu_correction/run_ab.sh`|`make -B`, `config=2_lanes_512`, clang/LLVM18、`ENV_DEFINES`|
|运行器|同脚本|`Vara_tb_verilator`, 每 case 三次，日志内含 `[hw-cycles]` 与 SUCCESS|
|产物|`research/ara_barrett_vminu_correction/runs/{full_*,regonly_*}`|`meta.env`, `build.log`, `app.elf`, `app.dump`, runs；结果表已从原始日志重提取|

## Roofline/事务审计

正式脚本位于 `report/roofline_ara_fhe/scripts/`，包括 `run_ara_fhe_ceilings_v1.sh`、`run_roofline_v2.sh`、Barrett V5～V17 run/build/analyze 脚本。根 `data/ara_barrett_v6a5*.csv` 是已生成派生数据，不当作新的硬件原始采样。报告中的 frozen Ara commit、Verilator 版本和 config 是历史运行声明；当前工作树存在修改，除产物内 hash/日志明确绑定者外均为 `UNKNOWN_DO_NOT_DELETE`。

## 不能自动补齐的绑定

当前环境无法仅凭 mtime 证明每个旧 ELF 对应的当时源码、RTL、testbench 和 toolchain；assertion 诊断日志也不等于有效实验。所有未绑定对象保留原位并标记 `UNKNOWN_DO_NOT_DELETE`，不阻止已闭合结果的整理。
