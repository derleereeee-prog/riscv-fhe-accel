# 2026-07-27～2026-08-10：Roofline 与 Barrett 闭环

本阶段按“报告 → 原始日志 → ELF/反汇编 → 构建脚本/源代码 → 数据/图”核对。这里只整理与归档，不删除或移动原始文件；证据不足的对象统一标为 `UNKNOWN_DO_NOT_DELETE`。

## 已锁定范围

- `report/roofline_ara_fhe/`：Roofline V2/V2b/V2c、Barrett attribution 与 V5～V17 的事务、scoreboard、VLSU、lane 身份审计。按 mtime 做了范围分层：窗口内（07-27～08-10）90 份报告、1,504 个运行资产、270 个数据/图、118 个脚本和 1 个生成二进制；窗口后仍保留的相关对象另有 18 份报告、190 个运行资产、9 个脚本。总 manifest 见 [manifest](../../analysis/roofline_barrett_0727_0810_manifest_2026-08-17.tsv)，范围见 [scope TSV](../../analysis/roofline_barrett_0727_0810_scope_2026-08-17.tsv)。mtime 只是边界线索，不是历史证明。
- `research/ara_barrett_vminu_correction/`：Candidate S (`vsub+vminu`) 的计划、结果、V13 cadence attribution、构建/运行脚本及全部 A/B、register-only、V13 原始产物。
- `report/group_meeting/REPORT_2026-08_ARA2_ROOFLINE_BARRETT_GROUP_MEETING.md` 及根目录 `data/ara_barrett_v6a5*.csv`：阶段结论和身份/scoreboard/VLSU 派生表。

原始结果字段已从 438 个日志提取至 [results TSV](../../analysis/roofline_barrett_0727_0810_results_2026-08-17.tsv)。`PASS` 只表示日志中出现成功标记；`CHECK_FAILURE` 保留原始 assertion/失败信号，不把失败实验改写成结论。

窗口后的 V13～V17 等对象没有被删除或混入本阶段结论，scope TSV 标为 `POST_WINDOW_RETAIN`，留待后续阶段继续处理。

## 时间线与核对结论

1. **07-27～07-28，Roofline V2/V2b/V2c。** V2 是物理 AXI payload roof，不是 DDR/L2/VRF 总带宽；正式 13 行通过正确性、三次复跑、monitor on/off 等检查。unit-stride load/store、copy、indexed load/store 形成 ceiling；`vrgather` 为 0 AXI 的 VRF/permute 参考。Barrett、ModDown、NTT butterfly、ModMAC、FastKS 没有等价单资源 roof，报告明确保留 unresolved，不能仅凭低 B/c 宣称 memory-bound 或 compute-bound。
2. **07-27 起，Barrett attribution。** 原始完整 Barrett 三次为 83,457 cycles；copy 8-group 为 27,524；register-only 1/4/8 stream 为 63,526/55,234/54,053；full-memory 1/2/4/8 group 为 84,553/70,004/68,613/69,619。交通/正确性不变，但无内部 VLSU/VRF/FU stall counter，故这是调度/资源归因证据，不是唯一瓶颈证明。
3. **事务与身份审计。** V6A～V8/V12～V17 逐步从 native VID、lane、element group、静态图，发展到 scoreboard generation、VLSU request/response、MFPU/ALU/MASK accept、WB 和 consumer join。V9/V13 证据显示大多数消费者为 `READY_BUT_NOT_ISSUED`，而不是长 MFPU RAW 阻塞；但部分 monitor 没有独立 scoreboard set/release、完整 FU blocked reason 或 VLSU/VSTU owner，因此保留边界。
4. **08-10，Candidate S 闭环。** 源码 `external_repos/ara/apps/fhe_barrett/kernel/barrett.c` 在 `BARRETT_CORRECTION_VMINU` 下以两次 `vsub`+`vminu` 替换两次 `vmsgeu`+masked `vsub`；`run_ab.sh` 用同一 `2_lanes_512`、编译器、输入和 simulator 构建/运行 A/B。完整 kernel 83,457→68,610，三次复跑均成功，减幅 17.79%，speedup 1.2164×；Candidate S V13 的 14,819 steady-state + 28 edge closure 只作观测性事件归因，不与 V2a fenced 83,467 混数。

## 结果边界

- 用户所述“Barrett/ModDown 并非仅受顺序 L2 带宽限制”可作为**排除性结论**：AXI-only roof 未闭合，且 copy/register/full-memory 对照与 correction A/B 显示软件数据流/执行资源影响；不可升级为“已证明 compute-bound”。
- 83,467（Roofline V2a fenced）与 83,457（Barrett attribution/Candidate A）是不同 artifact；68,791（V13 frozen trace）也不同于 68,610（Candidate S full A/B）。三者不合并。
- 历史报告宣称 Ara commit `ab4158aeeb552a5b6f9aebed7fca0e51aa003534`、`2_lanes_512`、SEW64/LMULm1、Verilator 5.020；当前工作树存在后续修改，现行 ELF/RTL 绑定若未由 hash 直接证明，标 `UNKNOWN_DO_NOT_DELETE`。

## 去向矩阵

|对象|处理|去向|状态|
|---|---|---|---|
|阶段报告/结论|保留原位，加入索引|`report/roofline_ara_fhe/`、`research/ara_barrett_vminu_correction/`|已核对|
|原始日志、ELF、dump、CSV、图|保留原位，不移动|各自 `logs/`、`runs/`、`data/`、`graphs/`|已盘点；绑定不足处 UNKNOWN_DO_NOT_DELETE|
|分析/构建/运行脚本|保留原位并在索引登记|各自 `scripts/`、`run_ab.sh`、`analyze_v13.py`|已核对入口；运行时环境仍依赖现行树|
|`__pycache__` 等生成物|不删除|原目录|UNKNOWN_DO_NOT_DELETE|

## 命令与源绑定

Candidate A/B 的真实构建入口是 `research/ara_barrett_vminu_correction/run_ab.sh`：`make -B bin/fhe_barrett{,_regonly} config=2_lanes_512`，clang target `riscv64-linux-gnu`，LLVM 18 objdump/strip，simulator `external_repos/ara/hardware/build/verilator/Vara_tb_verilator`。Roofline ceilings 入口是 `report/roofline_ara_fhe/scripts/run_ara_fhe_ceilings_v1.sh`。源码和宏位置已核对；生成 ELF/dump 与**当前**源码的时间/hash 一致性没有全量重建，故不能假定可复现。

## 证据待办（不阻塞其它阶段）

以下均已记录而未删除：当前 Ara tree 与历史 frozen commit 的差异、部分 monitor assertion 实验（它们是诊断/无效采样，不是成功结论）、失败的 `roofline_v2_baseline/barrett_core_u64` 和 `ntt_openfhe_n1024_fixed`、以及未能从日志绑定到唯一源版本的旧 ELF。它们统一为 `UNKNOWN_DO_NOT_DELETE` 或 `CHECK_FAILURE`，等待后续总索引处理。
