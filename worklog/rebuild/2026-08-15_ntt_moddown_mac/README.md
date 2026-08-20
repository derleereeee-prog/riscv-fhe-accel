# 2026-08-15：NTT、ModDown、MAC 收敛批次

本阶段把三条结果链分开核对：NTT 的跨 butterfly 调度与依赖观测、ModDown 的 A1/A2 两级 branchless correction、Modular MAC 的 M0/M1 一次性替换。全部原始文件保持原位；证据不足或无法证明历史绑定的对象标为 `UNKNOWN_DO_NOT_DELETE`。

## 文件范围与原始证据

六个研究目录共 275 个文件（manifest 中 11 报告、214 运行资产、10 脚本、15 ELF/dump 等生成物及其它源/数据）。[完整 manifest](../../analysis/0815_ntt_moddown_mac_manifest_2026-08-17.tsv) 和 [原始结果抽取](../../analysis/0815_ntt_moddown_mac_results_2026-08-17.tsv) 记录每个路径、hash、日志周期和成功标记。日志中没有周期的 build/host 日志不被误当作硬件结果。

## 时间顺序与核对结果

### 1. NTT 跨 butterfly ILP

`archives/phase/2026-08-15/ntt_ilp/RESULTS.md` 与 `run_staircase.sh` 对 N=1024、S3 branchless、`2_lanes_512` 的 P0/U2/I2/U4/I4 阶梯逐项闭合：P0 84,003 → I4 81,228 forward cycles，2,775 cycles、3.3035%、1.03416×；I4 保留为下一调度基线。U2/U4 纯 unroll 反而变慢，I4 的真实净收益主要来自阶段 3–7 的独立 butterfly overlap，阶段 8/9 tail 受寄存器/代码压力限制。

### 2. NTT N=4096 最终 closeout

`archives/phase/2026-08-15/ntt_closeout/README.md`、`AUDIT.md` 和 `runs/n4096/*` 锁定 H4/BEST：branchless K0 382,918 → H4 359,329 forward cycles，降低 6.1603%；相对原 masked serial O0 为 1.3883×。全 round-trip 结果、正确性、静态指标和 H4 ELF provenance 均由 `scripts/verify_closeout.py` 复核。这里的 `[hw-cycles]` 是完整 round-trip 窗口，不能替代 `[rvv-forward-cycles]`；observer/dependency 目录的 358,854/382,688 是 observation-only 窗口，报告已明确区分。

### 3. NTT 依赖闭环

`archives/phase/2026-08-15/ntt_dependency/FINAL_REPORT.md` 是 observation-only，不改源码、编译参数、ELF、RTL 或 H4 schedule。稳定 GID/lane/queue 绑定通过 `identity_validation.csv`；可测 operand delivery 为约 1–2 cycles，`writeback→scoreboard-release`、精确 opcode producer/consumer FU accept 等仍 unresolved。结论是瓶颈主要为算法 RAW，H4 通过 latency hiding 获益，不是缩短 Ara 内在 producer latency。

### 4. ModDown A1（A–E）

`research/ara_moddown_ae_branchless_v1/RESULTS.md` 的 B0/A1 三次 full replay 为 47,699/46,355 cycles，1.028994×，正确性和 1,000,000 随机 edge host test 通过，A1 保留。源码只替换 borrow correction；F–U Barrett tail 未改变。build log 显示使用 detached `.worktrees/ara-roofline-v2-baseline/apps`、clang RVV、`FHE_N=256/FHE_SIZEQ=7/NR_LANES=2/VLEN=512`；该历史 worktree 绑定保留为报告事实，当前路径可复现性不假定。

### 5. ModDown A2（完整 branchless）

`research/ara_moddown_full_branchless_v2/RESULTS.md` 只把 A1 的两处 Barrett C1/C2 换成 `vsub+vminu`，A–E 保持 A1。A2 三次均 33,811 cycles；相对 A1 为 1.371004×，相对 B0 为 1.410754×，交通、frame、spill 和正确性边界按报告声明保留。A2 是当前 ModDown 最佳，应保留；不能把 A1 的 1.029× 写成完整 ModDown 最终加速。

### 6. Modular MAC M1

`research/ara_modular_mac_full_branchless_v1/RESULTS.md` 的 M0/M1 三次 full replay 为 24,751/20,147 cycles，1.228520×，正确性通过；产品 C1/C2 与 accumulator correction 全部改为 `vsub+vminu`，AXI traffic、ELF size、frame/spill 不变。由于日志没有 FU accept counter，动态指令数来自固定迭代次数与反汇编闭合，不伪造 runtime event trace。

## 统一边界

- NTT 的 84,003/81,228（N=1024）与 382,918/359,329（N=4096）是不同参数、不同 ELF，不能直接比较。
- NTT final closeout 的 359,329 是 forward window；dependency observer 的 358,854 是另一个 observation-only artifact。
- ModDown A1、A2 和 MAC M1 均是软件/编译产物改动，报告声明未改 Ara RTL；当前工作树及 detached worktree 的历史绑定不自动视为已证明。
- 所有失败、诊断、build、host edge 或无法绑定的文件均保留，状态为 `UNKNOWN_DO_NOT_DELETE`，不执行删除或物理移动。

## 去向

研究报告、源快照、ELF/dump、日志、CSV、脚本继续留在各自 `research/` 目录；本阶段只由 [worklog 总索引](../../README.md) 和下列矩阵引用。
