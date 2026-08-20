# 文件状态与迁移去向

逐文件状态和 SHA-256 见 [manifest](../../analysis/poly_mac_0713_0718_manifest_2026-08-17.tsv)。本阶段不删除证据；所有文件初始状态为 `UNKNOWN_DO_NOT_DELETE`，下表是处理规则。

| 对象 | 处理状态 | 目标/前置条件 |
|---|---|---|
| `research/poly_mac/*.md` 阶段报告/设计 | 可作为历史文档归档 | 先修正内部相对链接，归入 `archive/2026-07-13_to_2026-07-18/poly_mac/reports/` |
| `research/poly_mac/logs/*` | 原始执行证据，整目录保留 | 归入 `archive/.../logs/`，不得拆散 build/run/ELF/dump；当前先原位保留 |
| `research/poly_mac/scripts/*`、`tests/*` | 可复现脚本/测试 | 复制工具链和输入参数后再迁移；保留 canonical index |
| `external_repos/ara/apps/fhe_fastks_direct*` 源码、ELF、`data.S`、`.o` | 历史绑定不闭合 | Ara dirty snapshot、编译命令、ELF hash 闭合后才能归档；当前 `UNKNOWN_DO_NOT_DELETE` |
| `external_repos/ara/hardware/tb/verilator/ara_tb.cpp` 32 MiB 修改 | 影响 N=4096 加载和结果 | 必须与 07-14 retry 的 Verilator build 绑定；不能与后续 RTL 修改混为官方 Ara |
| `decomp/keyswitch_prof_override.cpp`、`benchmark/bench_poly_mac.c` | 项目源码/host probe | 保持 active source path；阶段索引链接，不移动到纯历史目录 |
| `gem5` `results`/日志 | kernel-level 对照 | 与 binary、`gem5-model` 参数、stats/config 一起归档；不可只留 speedup |
| `research/poly_mac/g2_barrett_tail/` | 07-23+ 后续专题 | 不纳入本阶段，另建阶段索引 |

## 不得误合并的结果

- 07-14 N=4096 的 12.6343% 是真实 direct-kernel 首轮方向性结果，含 metadata hoist 混杂项。
- 07-17 N=256 的 13.1635% 是统一 metadata 后的公平 direct-kernel 结果，但不是完整 OpenFHE。
- 07-18 gem5 的 73.8% 是 gem5 kernel-level dataflow 对照，不是 Ara 周期或端到端收益。
- `mapping_sizeql3_n256_correct.log` 和两个 OpenFHE RVV probe mismatch 日志必须保留为失败证据；不能只保留成功的 scalar probe。
