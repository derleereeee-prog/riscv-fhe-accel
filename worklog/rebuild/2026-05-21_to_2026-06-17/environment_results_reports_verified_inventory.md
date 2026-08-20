# 逐文件重审：安装树、环境、结果、报告与根目录资产（2026-05-21～06-17）

> 状态：`IN_PROGRESS_NOT_A_STAGE_CONCLUSION`。本页覆盖 `c317bdb` 历史快照中未由模块页覆盖的对象；所有树 ID、文件数和字节数已由 Git 树直接核对。

## 1. 完整 bundle 清单

| 历史 bundle/文件 | 直接核对的内容 | 状态与处置 |
|---|---|---|
| `openfhe-install-purescalar/`，tree `dc6d439ca5ae4a1ef6771426eb9fd0c2c0d95048`，357 文件，3,955,056 B | include、CMake package/export、静态库安装描述；`OpenFHEConfig.cmake` 含绝对路径、Clang 18.1.3、`rv64gc`、MATHBACKEND=4；`core/ntt/ntt-rvv.h` 是相对链接文本 | `REPRODUCTION_CRITICAL_BUT_NONRELOCATABLE`; 不移动、不删。任何迁移后必须重建或重写 config，不可保留原绝对路径假装有效 |
| `.contam_bak/`，tree `b6ddcf03368e87e069da7d2192e1d5f4e02e63a1`，4 文件，129,720 B | 被污染前/相关 OpenFHE 的 CMake、`poly-impl.h`、`mubintvecnat.h`、`transformnat-impl.h` 备份 | `PRIMARY_CONTAMINATION_EVIDENCE`; 必须保留，禁止整理成普通临时文件 |
| `results/`，tree `a5fa2eb8e0ef34948ed39aa519b1ca8f04853537`，28 文件，1,675,963 B | cfg1/2/3/4 各自 `citations.bib`、`config.dot/.pdf/.svg/.ini/.json`、`stats.txt` | `UNKNOWN_DO_NOT_DELETE`; 4 份配置/统计的生成命令和实验身份尚未闭合 |
| `gem5-model/`，tree `51b0dd64c19d69ce36088dc7e1379e8ecbd38506`，3 文件，13,370 B | `main.py`、`caches.py`、`func_units.py` | `HISTORICAL_MODEL_CURRENTLY_CHANGED`：当前 `main.py` 已改；历史命令必须从 tree 恢复 |
| `example-ofhe-app/`，tree `d52a32738430db5118b0a59f7922c1bb96432e0c`，3 文件，16,240 B | `CMakeLists.txt`、`neural-net.cpp`、`neural-net-small.cpp` | `UNKNOWN_DO_NOT_DELETE`; 当前 build/ m5out 不在历史树，未建立映射 |
| `gem5-results/neural-net-small-{rvv,scalar}.log` | 工作树中存在的 05-21 日志 | `UNKNOWN_DO_NOT_DELETE`; 不在 c317bdb tree，需下一轮逐行对命令/二进制 |
| `report/` 历史 10 文件、根 `REPORT_2026-06-09_JUSTIFY_SPEEDUP.md`、`VERIFICATION_GUIDE.md` | 05-25～06-06 报告、NTT 小 N/对照、DCRT copy 调查、基线修正、三口径验证 | 三者均已迁到 `report/legacy_software/`；11 个报告 blob 和 verification guide blob 已逐一比对相同。报告实体不可删；见下表 |
| `reference-paper/`，tree `4812fecbf72be9f5658e7e8075bae1140b8a89ac`，3 文件，57,680 B | 三份相关工作笔记 | `HISTORICAL_REFERENCE_KEEP` |

历史 `results/` 的 28 条逐文件清单已核过：`cfg1_512bit`、`cfg2_2x512bit`、`cfg3_1kbit`、`cfg4_2kbit` 每档均有 citation、dot/pdf/svg、ini/json、stats；前三档 `stats.txt` 分别为 241,448 / 242,052 / 246,805 B，第四档为 0 B。`config.ini` 显示四档都是 `BaseO3CPU`、1 GHz、2 GiB memory range、ELEN=64；VLEN 依次为 512、512、1024、2048。`cfg2` 相较 `cfg1` 少两个 segmented SIMD memory op class，不能仅从目录名“2x512bit”假定含义。它们没有足够的 workload 命令—二进制—结果闭环，故仍为 `UNKNOWN_DO_NOT_DELETE`，也不得把空 `stats.txt` 当垃圾删除。

本次也发现不在 `c317bdb`、但位于第一阶段功能根中的未跟踪候选：`pmul/bench_barrett_fused.c`、`decomp/dcrtpoly_approx_moddown_prof_override.cpp`、`benchmark/bench_matvec_profile.cpp`、`benchmark/bench_pmul_fused_smoke.cpp`、`benchmark/profile_runtime.cpp`，以及 `reference-paper/ARV_Q/` 的 PDF/text/Zone.Identifier。它们全为 `UNKNOWN_DO_NOT_DELETE`；需在后续日期阶段建立来源与调用关系，不能回填为 5–6 月历史文件。

文件系统层还存在被 Git 忽略的派生产物，均不能因“ignored”被删除：`automorph/bin/`、`automorph/m5out/`、`ntt/bin/`、`pmul/bin/`、`pmul/m5out/`、`decomp/bin/`、`benchmark/bin/`、`benchmark/m5out/`、`example-ofhe-app/build*/`、`example-ofhe-app/m5out/`、`gem5-model/__pycache__/`；另有 `benchmark/logs/20260709_094004/` 的 8 条日志。前者是否对应 5–6 月历史二进制/输出尚无证据，后者日期已明确是后续阶段；一律 `UNKNOWN_DO_NOT_DELETE`，在完整二进制—命令—输出追溯前不得归档或清理。

## 2. 报告的逐项状态

| c317bdb 历史路径 | 当前路径 | 状态 |
|---|---|---|
| `report/REPORT_2026-05-25.md` | `report/legacy_software/REPORT_2026-05-25.md` | `HISTORICAL_SUPERSEDED_PERFORMANCE` |
| `report/REPORT_2026-05-28.md` | `report/legacy_software/REPORT_2026-05-28.md` | 同上 |
| `report/REPORT_2026-05-30.md` | `report/legacy_software/REPORT_2026-05-30.md` | 同上 |
| `report/REPORT_2026-06-04.md` | `report/legacy_software/REPORT_2026-06-04.md` | 同上 |
| `report/REPORT_2026-06-06_BASELINE_FIX.md` | `report/legacy_software/REPORT_2026-06-06_BASELINE_FIX.md` | `PRIMARY_CORRECTION_EVIDENCE` |
| `report/REPORT_2026-06-06_THREE_BASELINE.md` | `report/legacy_software/REPORT_2026-06-06_THREE_BASELINE.md` | `PRIMARY_METHOD_EVIDENCE` |
| `report/NTT_SCALAR_CONTROL.md` | `report/legacy_software/NTT_SCALAR_CONTROL.md` | `SUPERSEDED_PREMISE_KEEP_EVIDENCE` |
| `report/NTT_SMALLN_OPT.md` | `report/legacy_software/NTT_SMALLN_OPT.md` | `REJECTED_CANDIDATE_KEEP_EVIDENCE` |
| `report/REPORT_DCRTPOLY_COPY_INVESTIGATION.md` | `report/legacy_software/REPORT_DCRTPOLY_COPY_INVESTIGATION.md` | `HISTORICAL_ANALYSIS_KEEP_WITH_BASELINE_WARNING` |
| `report/TFHE_BLINDROTATE_INVESTIGATION.md` | `report/legacy_software/TFHE_BLINDROTATE_INVESTIGATION.md` | `HISTORICAL_ANALYSIS_KEEP_WITH_BASELINE_WARNING` |
| `REPORT_2026-06-09_JUSTIFY_SPEEDUP.md` | `report/legacy_software/REPORT_2026-06-09_JUSTIFY_SPEEDUP.md` | blob `8505c192…` 相同；历史路径迁移，不是丢失 |
| `VERIFICATION_GUIDE.md` | `report/legacy_software/VERIFICATION_GUIDE.md` | blob `e268fcf8…` 相同；`PRIMARY_REPRODUCTION_EVIDENCE`，历史路径迁移，不是丢失 |

## 3. 其余根目录历史对象

`TODOlist.md`、`barrett.patch`、`keyswitch_mul_rvv_plan.md`、`research-plan-V0.1.md`、`riscv64-toolchain.cmake`、`.gitignore` 与 `协作.md` 均属于历史快照。前五者当前 blob 未变；`.gitignore` 已变；`协作.md` 当前路径缺失。它不是无名乱码：内容记录了“每阶段写报告、按 ntt/pmul/decomp/benchmark 分区、质疑未验证结论”的项目治理原则。所有对象均为 `UNKNOWN_DO_NOT_DELETE`，其中 `riscv64-toolchain.cmake`、`barrett.patch`、`协作.md` 分别是构建、注入、可追溯治理证据，不得按“过程文件”清理。

`barrett.patch` 的精确作用是向 `mubintvecnat.h` 加 `barrett_rvv.h`，并在 `ModMulNoCheckEq` 的 64-bit / Barrett 条件下调用 `barrett_mul_rvv_u64m1`；`keyswitch_mul_rvv_plan.md` 记录该注入的调用链和约束。`riscv64-toolchain.cmake` 记录 clang 的 `riscv64-linux-gnu` 目标、`rv64gcv`/`lp64d` 和不使用 `--sysroot` 的原因。这些是移动后必须更新的文档与构建引用，尚未授权移动。

## 4. 第一阶段的已知不可移动边界

- install tree 的 CMake export 中硬编码 `/home/derleere/NTT-RVV-project/openfhe-install-purescalar`；移动它必破 build，不经重新配置绝不能迁移。
- 357 个 install 文件虽为 bundle，但其树 ID 已冻结，未来 manifest 可以以 tree ID 加完整 Git path list 证明完整性；当前不将其压缩、删除或再生成。
- 历史性能报告和 source/object/data 的对应关系仍需对每条验证命令闭合；这项尚未完成，故本页不构成阶段完成声明。

## 5. 已执行的路径/链接核对

- 对历史 tree 中每个非报告路径执行当前路径存在性检查：`automorph`、`ntt`、`pmul`、`decomp`、`benchmark`、`gem5-model`、`example-ofhe-app`、`openfhe-install-purescalar`、`.contam_bak`、`results`、`reference-paper` 均为 **0 个缺失路径**。
- `openfhe-install-purescalar/include/openfhe/core/ntt/ntt-rvv.h` 在历史 tree 中是 mode `120000` 的符号链接，链接文本为 `../../../../../ntt/ntt-rvv.h`。常规 `git hash-object <path>` 会跟随链接并错误地把目标 header 当作“安装树文件改动”；该项应标为 `SAME_SYMLINK_TARGET_TEXT`，不能计为 install tree 内容变化。
- 历史 `report/` 的 10 个路径在当前均不存在，是 Git 已记录的 rename 到 `report/legacy_software/`，而非丢失；迁移时必须保持该 old→new 映射。
- 对历史 Markdown 的本地 Markdown 链接做启发式检查，未发现本项目工作文件链接断裂；检查到的缺项均为 OpenFHE 安装树 README 中的外部/发布不完整链接，和本次目录整理无关，仍不改写。
