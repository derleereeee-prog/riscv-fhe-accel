# SUPERSEDED — 非逐文件完整审计（不得据此移动、删除或归档）

# 2026-07-07 ～ 2026-07-12：Ara2 未扩展硬件 Baseline 审计草稿

> 审计日期：2026-08-15。范围：Ara2 bring-up、计数口径、gem5/Ara 对齐、07-09～12 的 FHE-like app、NTT 同算法 smoke、gem5 sensitivity。
>
> **2026-08-15 状态更正：本文件只做了目录/报告/日志抽样，不是逐文件审计；已被打回重做。不得使用其任何状态或迁移建议。**
>
> **2026-08-17 更新：本文件继续作为 superseded 草稿，不是现行索引。实际 20-app/124-file 清单、绑定审计、日志抽取和迁移判定统一以 `worklog/rebuild/2026-07-07_to_2026-07-12/` 及其 manifest 为准；下文旧的“18 个 app”和旧目标路径不得引用。**
>
> 原则：不执行移动/删除。证据未闭合的对象一律为 `UNKNOWN_DO_NOT_DELETE`。本阶段文件大多在根仓库 2026-07-18 的单次提交 `dbbb8f2` 中进入 Git；文档正文日期和日志时间戳才是本阶段的时间证据。

## 1. 边界、版本与主要风险

| 对象 | 可确认事实 | 状态 | 结论 |
|---|---|---|---|
| 根仓库 | `dbbb8f2` 将 baseline 文档、脚本、状态文件和报告纳入 Git | `HISTORICAL_TRACKED_LATE` | 可用 Git 保留该提交快照，但不能以提交日期替代实验日期 |
| Ara 子仓库 | 当前 HEAD=`ab4158ae…`; `apps/fhe_*` 均未跟踪，RTL/Makefile 亦有修改 | `UNKNOWN_DO_NOT_DELETE` | 当前 app 源码不能证明就是 07-07～12 当期版本；禁止移动、清理、覆盖或以当前代码重新解释历史周期 |
| 基线原则 | 配置为 Ara `2_lanes_512`；`[hw-cycles]` 是后续性能主口径，`sw-cycles`/普通 app 输出不可替代 | `HISTORICAL_METHOD_PRIMARY` | 以 `ARA2_CYCLE_COUNTING_METHOD.md` 和 `ARA2_FHE_BASELINE_REPRO.md` 为唯一规范入口 |
| gem5/Ara 比较 | 两个平台的 VLEN、LSU、cache、时序和应用层次不同 | `CURRENT_VALID_SCOPE_LIMIT` | 不允许直接比较绝对 cycle 或用 Ara 取代此前 gem5/OpenFHE workload 结论 |

## 2. 任务线与结论状态

| 日期/线 | 已完成工作 | 可用结论 | 状态与建议位置 |
|---|---|---|---|
| 07-07 | 定义 pre-extension suite、Ara2 微架构和 ISA-extension 决策规则 | 先测未扩展 Ara；先做可被普通 RVV 消除的数据流优化；不能将 Ara 直接当 gem5 替代 | `HISTORICAL_METHOD_PRIMARY`; 现行入口为 `worklog/rebuild/2026-07-07_to_2026-07-12/` |
| 07-08 | hello_world、dotproduct bring-up；循环计数口径；gem5 关键微核复跑 | RTL flow 成功；hello_world 的 `hw-cycles=0` 不是性能数据；Barrett/Automorph gem5 微核可现场复跑 | `HISTORICAL_REPORTED_NOT_RERUN_2026-08-15` |
| 07-09～10 | 批量 FHE-like bare-metal app（arithmetic/movement/composite）与日志编排 | 实际日志覆盖 20 个 app；07-09 批次大量 `rc=124/2`、07-10 heavy 有 `rc=143`，这些是超时/中止记录，不能误标为性能失败或成功 | 原始日志 `PRIMARY_EVIDENCE`; 逐 app 保留 |
| 07-10 | 单项分析与候选收敛 | Barrett/ModDown/Poly-MAC modular chain 是优先方向；Copy/Automorph 是移动对照；ModAdd 非优先；workload-like 仅 synthetic | `HISTORICAL_ANALYSIS_VALID_WITH_SCOPE_LIMITS` |
| 07-11 | full NTT 尝试、KL/Pease 同算法移植、gem5/Ara gap 与 sensitivity | `fhe_ntt_full` 是 DIT/GS，算法不一致，明确无效；`fhe_ntt_kl_pease` N=64/256 smoke 对齐 scalar reference，尚非最终 baseline | full NTT=`INVALID_FOR_BASELINE_KEEP_RECORD`; KL/Pease=`SMOKE_VALID_NOT_FINAL` |
| 07-12 | split 实验与 gem5 sensitivity | 当时大规模 Ara 运行在人工 timeout 下没有完整周期；不能推出“不扩展”。sensitivity 显示 task 形态/LSU 对 gem5/Ara gap 有影响，但不能单因归因 | `HISTORICAL_PARTIAL_EVIDENCE` |

## 3. 规范文档与迁移状态

| 现路径 | 内容 | 状态 | 计划位置（未执行） |
|---|---|---|---|
| `hardware_baseline/ARA2_BRINGUP_PLAN.md`, `ARA2_MICROARCH_BASELINE.md` | bring-up 目标、Ara2 架构、适用/不适用边界 | `HISTORICAL_METHOD_PRIMARY` | `worklog/rebuild/2026-07-07_to_2026-07-12/` 的索引入口；实体暂留 |
| `ARA2_CYCLE_COUNTING_METHOD.md`, `ARA2_FHE_BASELINE_REPRO.md` | `[hw-cycles]` 规则、编译/仿真流程、工具链 | `REPRODUCTION_CRITICAL_COMMANDS_NOT_RERUN` | 保持 `hardware_baseline/`；作为全项目规范，不按时间搬走 |
| `ARA2_GEM5_BASELINE_ALIGNMENT.md`, `PRE_EXTENSION_BENCHMARK_{BASELINE,INVENTORY}.md`, `RVV_DATAFLOW_OPTIMIZATION_CHECKLIST.md` | baseline 定义、对齐矩阵、任务库存、数据流检查 | `HISTORICAL_METHOD_PRIMARY` | 保持 `hardware_baseline/`；时间索引链接 |
| `ARA_TOMORROW_RUNBOOK.md`, `hardware_baseline/scripts/*.sh` | 当期批量启动、监控、split/large batch 运行方式 | `HISTORICAL_ORCHESTRATION_NEEDS_PATH_AUDIT` | `archive/2026-07-07_12_ara2-baseline/scripts/` 的逻辑索引；脚本先原地保留 |
| `report/hardware_baseline/REPORT_2026-07_*.md`, `BASELINE_SPLIT_EXPERIMENTS_20260712.md` | bring-up、gem5 rerun、EvalRotate/MatVec、split 记录 | `HISTORICAL_PRIMARY_REPORTS` | `worklog/rebuild/2026-07-07_to_2026-07-12/report_inventory.md`；实体暂留 |
| `report/hardware_analysis/{BARRETT,NTT_BFLY,AUTO_PRECOMP,COPY_LAYOUT,MODADD_DIRECT,MODDOWN_STEP,SIGNED_DECOMP_DIRECT,FASTKS_INNER,POLY_MAC_DIRECT,EVALADD_LIKE,EVALMULT_PT_LIKE,EVALROTATE_LIKE,MATVEC_TFHE_WORKLOAD_LIKE}.md` | 单项 12 类分析 | `HISTORICAL_ANALYSIS_VALID_WITH_SCOPE_LIMITS` | 同上 `analysis/` |
| `FULL_NTT_INVALID_ATTEMPT.md` | 非同算法 NTT 的否决记录 | `INVALID_FOR_BASELINE_KEEP_RECORD` | `archive/.../rejected-or-invalid/` |
| `NTT_KL_PEASE_ARA_BASELINE.md`, `GEM5_ARA_{SPEEDUP_GAP_INVESTIGATION,GAP_V1,PARAMETER_GAP_RESEARCH}.md`, `ARA2_BENCH_SYNTHESIS_AND_EXTENSION_CANDIDATES.md` | 同算法 smoke、gap 分析、候选决策 | `HISTORICAL_DECISION_EVIDENCE` | `worklog/.../analysis/` |

## 4. 实现资产：Ara app 与对应角色

以下目录当前都在 `external_repos/ara/apps/`，包含常见的 `main.c`、`kernel/*.c/.h`、`data.S`（部分还含 `script/gen_data.py`）。它们是本阶段证据所依赖的实现，但 Ara 子仓库未跟踪，故每一个均为 `UNKNOWN_DO_NOT_DELETE`；不得因它在“external”目录下而误当作可重拉的第三方文件。

| app | 工作负载角色 | 结论状态 |
|---|---|---|
| `fhe_barrett`, `fhe_barrett_gem5_like` | 模乘/约减；跨平台对照 | `BASELINE_ANCHOR_WITH_SCOPE_LIMIT` |
| `fhe_ntt_bfly` | 局部 butterfly arithmetic | `LOCAL_SANITY_ONLY_NOT_FULL_NTT` |
| `fhe_ntt_full` | DIT/GS full smoke | `INVALID_FOR_COMPARATIVE_NTT_BASELINE` |
| `fhe_ntt_kl_pease` | 与软件 Korn-Lambiote/Pease 对齐的 NTT | `SMOKE_VALID_NOT_FINAL_BASELINE` |
| `fhe_auto_precomp`, `fhe_auto_2d`, `fhe_copy_layout` | indexed/2D automorph、连续布局搬运 | `MOVEMENT_REFERENCE_NOT_WORKLOAD_REPLACEMENT`；`auto_2d` 07-09 记录失败 |
| `fhe_modadd_direct`, `fhe_moddown_step`, `fhe_signed_decomp_direct` | 基础模加、ModDown、signed decomposition | `MICROKERNEL_VALIDITY_PER_APP_UNVERIFIED`; 不以 scheduler timeout 判断正确性 |
| `fhe_fastks_inner`, `fhe_poly_mac_direct` | raw MAC 与 modular MAC | `CANDIDATE_EVIDENCE_CONTINUED_IN_07-13+`；本阶段与后续 Poly-MAC 专题有边界重叠 |
| `fhe_switch_crt_basis_direct` | CRT basis switch | `PARTIAL_BASELINE`; 后续 debug 记录不属于本批 |
| `fhe_evaladd_like`, `fhe_evalmult_pt_like`, `fhe_evalrotate_like`, `fhe_matvec_like`, `fhe_tfhe_bootstrap_like` | synthetic composite/workload-like | `SYNTHETIC_ONLY_NOT_FULL_OPENFHE`；部分 07-09/10 batch 被 timeout/终止 |

## 5. 原始产物与日志：必须保留的分层

| 路径 | 证据价值 | 状态/处置 |
|---|---|---|
| `hardware_baseline/logs/ara_20260709_101809/`、`ara_seq_20260709_102804/`、`ara_small*20260709*/` | build/run/status 三元记录；反映批量调度而非单纯结果 | `PRIMARY_EXECUTION_EVIDENCE`; 保留完整目录、PID、status、build/run log |
| `ara_heavy_20260710_003413/`、`ara_missing_20260710_153847/` | 重任务完成/中止及缺失项追踪 | `PRIMARY_EXECUTION_EVIDENCE`; `DONE` 只代表脚本结束，不代表每 app 成功 |
| `ara_ntt_full*/`、`ara_ntt_kl_pease*/` | 07-11 NTT 失败尝试和同算法 smoke 的直接运行证据 | `PRIMARY_EVIDENCE`; full NTT 归 rejected，KL/Pease 留 active historical evidence |
| `results/pre_extension_baseline_2026_07/` | gem5 Barrett/Automorph/NTT 日志与 m5out config/stats | `HISTORICAL_REPRODUCTION_EVIDENCE`; 必须与 rerun 报告一起保留 |
| `results/gem5_sensitivity_20260711/`, `results/gem5_sensitivity_20260712/` | ldst/FU sensitivity 的 config 与 stats | `HISTORICAL_ANALYSIS_EVIDENCE`; 保留完整 config+stats，禁止只留 summary 数字 |
| 07-13 命名的 `ara_split*`, `ntt_fix_moddown*`, `poly_mac_diags*` | 时间上晚于本审计范围 | `OUT_OF_SCOPE_DO_NOT_MOVE_YET`；下一批审计处理 |
| `.pid`、`.rc`、`DONE.txt`、`status*.txt` | 批处理过程/终态元数据 | `UNKNOWN_DO_NOT_DELETE`；迁移时随父日志目录保留，不单独散落 |

已直接确认的调度终态：07-09 初始 batch 含 `rc=124`（timeout）、`rc=2`（构建/调用失败）；07-10 heavy 含 `rc=143`（被终止）。这些记录**不能**被汇总为“kernel 性能失败”；它们是本阶段调度/资源限制的过程证据。实际性能结论必须回指相应报告、完整 run log 和 `[hw-cycles]` 输出。

## 6. 构建命令、路径漂移与冻结条件

规范命令位于 `ARA2_FHE_BASELINE_REPRO.md`：在 Ara 根目录构建 `make bin/<app> config=2_lanes_512 ...`，随后在 `hardware/` 运行 `make simv config=2_lanes_512 veril_path=/usr/bin`。这些命令引用系统 clang、RISC-V sysroot、`VERILATOR_ROOT` 等环境状态，不能在移动目录后原样假定可用。

另有明确漂移：报告引用 `ntt/ntt-rvv.c`、`benchmark/bench_*.c` 等路径，而当前多为 `.cpp`；`ARA2_GEM5_BASELINE_ALIGNMENT.md` 已声明默认 make 链与历史日志链并不完全一致。因此所有命令的统一状态为 `COMMAND_NOT_YET_REVALIDATED`。迁移前必须补齐：Ara HEAD/dirty diff hash、每 app 源码 hash、config 文件 hash、完整编译命令、simv build 目录和预期 `[hw-cycles]`。

## 7. 本阶段的迁移决议（未执行）

1. 保留 `hardware_baseline/` 为跨阶段规范层；不把它拆散到时间目录。
2. 保留 `report/hardware_baseline/` 和 `report/hardware_analysis/` 的实体，以 `worklog/rebuild/2026-07-07_to_2026-07-12/` 建时间索引；其中 `FULL_NTT_INVALID_ATTEMPT.md` 进入 rejected/invalid 分类，而非删除。
3. Ara app、RTL、build 和 generated object 先全部 `UNKNOWN_DO_NOT_DELETE`。在为 07-12 建不可变 snapshot（文件清单+hash，必要时 tar）之前，严禁清理 `external_repos/ara/`。
4. 日志按一次运行目录整体归档，绝不把 `*.pid`/`status` 从对应 `run/build` 日志拆开。

## 8. 后续核对清单

- 为本阶段所列 20 个 app 生成 `path + SHA-256 + size + mtime` manifest，并标出后续专题改动覆盖范围（已完成，见现行索引）。
- 将每条报告表格链接到恰当的 run log/`[hw-cycles]` 行；找不到即降级为 `HISTORICAL_REPORTED_ONLY`。
- 对 `fhe_ntt_full`、`fhe_ntt_kl_pease` 建单独状态页，避免二者被未来检索混为“NTT baseline”。
- 校验 gem5 sensitivity 的 config.json/config.ini 与文档所称参数一致。
- 下一时间批次从 2026-07-13 的 FastKS/Poly-MAC、split、SwitchCRT debug 开始；不提前移动这些目录。
