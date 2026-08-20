# 逐文件重审：NTT（2026-05-21～06-17）

> 状态：`IN_PROGRESS_NOT_A_STAGE_CONCLUSION`。历史快照为 `c317bdb`，历史树 `ntt=218b6137083369e49a2070bf917d0e931a4f4c3e`，共 **7** 文件、**67,474 B**。

## 1. 逐文件清单

| 历史路径 | blob | B | 已核对作用 | 当前状态 | 处置 |
|---|---|---:|---|---|---|
| `Makefile` | `ca0bad91` | 1,159 | 构建 `ntt-rvv.o`、`batch_ntt_rvv.o`、`ntt_j_vec_rvv.o`、`test`，并含 `bench_ntt_ref` target | HEAD 未变 | 保留；历史构建入口 |
| `ntt-rvv.h` | `c8230d49` | 2,257 | KL forward、Pease inverse、batch、j-vector API 声明 | HEAD 未变 | 保留，活跃接口 |
| `ntt-rvv.cpp` | `8ce52335` | 33,387 | `ntt_korn_lambiote_vector`、`intt_pease_vector_mulh`、aux memory 生命周期；RVV gather/strided store 主实现 | HEAD 与工作树均已修改 | `UNKNOWN_DO_NOT_DELETE`；06-17 复现必须取历史 blob |
| `batch_ntt_rvv.c` | `65592895` | 6,966 | 8-polynomial batch（BATCH=8）forward/inverse 候选 | HEAD 未变 | 保留为历史候选；未确认是否接入 OpenFHE |
| `ntt_j_vec_rvv.c` | `1f6623d5` | 7,279 | 单多项式 j 维 DIT/GS 候选 | HEAD 未变 | 保留为失败候选证据，不得删 |
| `bench_ntt_ref.cpp` | `52bd7841` | 7,474 | 手写 scalar CT/GS 对照，调用 KL/Pease；N=1024/4096/16384 | HEAD 未变 | `PRIMARY_METHOD_EVIDENCE` |
| `test.cpp` | `b69ee0e` | 8,952 | standalone scalar/vector forward/inverse 对照与 cycle 打印 | HEAD 未变 | 保留，历史正确性/性能测试 |

## 2. 已验证结论边界

- `ntt-rvv.cpp` 的对象是 Korn-Lambiote forward 与 Pease inverse；不得与后续 Ara 的 DIT/GS `fhe_ntt_full` 混同。
- `bench_ntt_ref.cpp` 的标量实现是手写控制组，和 OpenFHE 集成 scalar baseline 不是同一口径；验证指南要求其 N=1024 scalar 周期约 104,394，用于与 OpenFHE pure-scalar 的约 109,780 交叉核对。
- `ntt_j_vec_rvv.c` 的历史报告记录 forward/roundtrip correctness 均 FAIL；其“NTT 1x/小 N 架构墙”解释被后续发现的 NTT 注入污染推翻。故该文件的存在、失败数据和实现分析有效，主性能结论为 `INVALID_PERFORMANCE_BASELINE`。
- `REPORT_2026-06-06_BASELINE_FIX.md` 将干净 N=1024/N=4096 NTT 分别修正为约 7.04x/6.72x；必须同时保留污染发现和三种 baseline 定义，禁止将旧 1x 数字与修正数字并列为同一结论。

## 3. 构建与复现状态

历史 Makefile 使用 `--target=riscv64-linux-gnu -march=rv64gcv -mabi=lp64d -fuse-ld=lld`；验证指南给出 `ntt/bin/bench_ntt_ref` 与 gem5 的交叉检查命令。`gem5-model/main.py` 在 HEAD 已变化，且 `ntt-rvv.cpp` 已变化，所有历史运行命令均标为 `COMMAND_REQUIRES_C317BDB_WORKTREE`。

`ntt/bin/` 当前存在 object、`test` 与 `bench_ntt_ref`，但这些生成物不在历史树中；尚未把二进制 hash 和 c317bdb 源/工具链/输出建立对应关系，故全部 `UNKNOWN_DO_NOT_DELETE`。

## 4. 迁移决定（仅本模块）

不得移动活跃 `ntt/` 源码。时间线目录只记录历史 tree/blob、报告和原始复现关系。未来归档时，`ntt_j_vec_rvv.c` 的逻辑状态是 `REJECTED_CANDIDATE_KEEP_EVIDENCE`，而不是可删文件。
