# 逐文件重审：Automorph（2026-05-21～06-17）

> 状态：`IN_PROGRESS_NOT_A_STAGE_CONCLUSION`。本页只记录已经由历史 Git blob、当前 Git diff 和历史文档原文三者直接核对的事实；未列出的历史阶段文件尚未完成逐文件重审。
>
> 历史快照：根仓库 `c317bdb`（2026-06-17），历史树 `automorph=6c5aa0c93d8da1bdbb6723071c36c5601aa0e855`，共 **15** 文件、**55,863 B**。

## 1. 逐文件清单

| 历史路径 | 历史 blob | B | 已核对作用 | 当前状态 | 处置 |
|---|---|---:|---|---|---|
| `automorph/AUTOMORPH_INTEGRATION_TASK.md` | `8a34c371` | 7,402 | OpenFHE 接入、两条实现路径、profile 记录 | Git HEAD 未变 | 保留；历史接入证据 |
| `Makefile` | `3ed96939` | 983 | `benchmark`、`run`、`clean` target；交叉编译/静态链接 | Git HEAD 已修改 | 保留；历史构建版本只能由 `c317bdb:automorph/Makefile` 复现 |
| `README.md` | `62f41598` | 1,011 | active/backup 文件与集成说明 | Git HEAD 未变 | 保留 |
| `REPORT.md` | `3088f562` | 7,947 | 初始算法、调试、standalone 数据 | Git HEAD 未变 | 保留；性能需按基线标签使用 |
| `automorph.h` | `99bcc94b` | 1,083 | scalar/naive/2D/precomp 函数声明 | Git HEAD 未变 | 保留，活跃接口 |
| `automorph_naive_rvv_backup.c` | `d68a2eab` | 2,156 | naive RVV 备份实现 | HEAD 与工作树均已修改 | `UNKNOWN_DO_NOT_DELETE`；需先比较本地改动 |
| `automorph_precomp_rvv.c` | `426a5b69` | 1,503 | OpenFHE precomp-table gather 实现 | HEAD 与工作树均已修改 | `UNKNOWN_DO_NOT_DELETE`；活跃源码不得移动 |
| `automorph_rvv.c` | `ad35e19a` | 4,752 | 2D HFAuto、indexed gather/scatter workaround | Git HEAD 未变 | 保留，活跃源码 |
| `automorph_rvv_stride_backup.c` | `3bb88598` | 3,223 | stride 版本；N=4096 page-size `vsse64` gem5 bug 的失败/对照实现 | Git HEAD 未变 | 保留，历史失败证据 |
| `automorph_scalar.c` | `cdc35698` | 364 | 标量 correctness oracle | Git HEAD 未变 | 保留，活跃 oracle |
| `bench_automorph.c` | `51d8651a` | 2,943 | N=4096…32768、多个 k、best-of-5 与逐元素比对 | Git HEAD 未变 | 保留，历史 benchmark 源 |
| `layer1-test.md` | `53c40d8f` | 13,439 | 05-21 报告/结果和复现命令 | Git HEAD 未变 | 保留，历史结果主文档 |
| `profile_counters.h` | `8f8a93d6` | 1,083 | profile 宏 | HEAD 与工作树均已修改 | `UNKNOWN_DO_NOT_DELETE`；不可用于 06-17 复现 |
| `results/bench_20260521_221222.txt` | `f5871b0d` | 3,812 | 05-21 已提交的原始 benchmark 输出 | Git HEAD 未变 | `PRIMARY_RESULT_EVIDENCE`，必须保留 |
| `rvv_internals.md` | `3b318e06` | 4,162 | RVV 指令/寄存器/cache 与 stride-vs-indexed 解释 | Git HEAD 未变 | 保留 |

## 2. 已验证实现关系

- `automorph_scalar` 是逐元素参考实现；`bench_automorph.c` 先生成该 reference，再验证 `automorph_rvv` 输出。
- `automorph_naive_rvv` 是直接向量化的功能对照；`automorph_rvv` 采用二维 HFAuto 分解和预计算表。
- `automorph_rvv_stride_backup` 因 N=4096 时 stride=4096 B 触发 gem5 v24.1.0.2 的 `vsse64` 问题而保留为 backup；当前 2D 实现改用 `vloxei64`/`vsoxei64` indexed access。
- `automorph_precomp_rvv` 是 OpenFHE 专用的 precomp gather 路径。历史接入记录同时提到 `automorph_precomp_rvv.h` 与 `automorph_precomp_scalar.c`，但它们**不在** `c317bdb` 的 15 个文件内；其来源/去向未闭合，故为 `UNKNOWN_DO_NOT_DELETE` 问题项，不得凭当前目录缺失而删除。

## 3. 数据、结论与限制

- 原始输出 `bench_20260521_221222.txt` 与 `layer1-test.md` 明确对应；后者记录 standalone、gem5 RiscvO3CPU、VLEN=512、`rdcycle`、best-of-5。
- 该 standalone benchmark 的正确性覆盖多个 N 和 k；其 2D 实现的 standalone 周期结果可作为历史原始结果保留。
- 文档中将 05-23 OpenFHE EvalRotate 的 1.85x/7,322,837 cycles 写为“pending re-run”；而整个 05-25～06-04 端到端性能序列还受后续 NTT scalar-baseline 污染修正影响。因此：**Automorph standalone 原始输出与 OpenFHE 端到端 speedup 必须分开存档。**

## 4. 命令和当前不可复现项

历史 `Makefile` 的入口为 `make benchmark`、`make run`；`layer1-test.md` 记录的直接运行形式为 `~/gem5.opt ../gem5-model/main.py bin/bench_automorph`。但历史命令使用当时的 `gem5-model/main.py`，而该文件在 HEAD 已修改；因此命令状态是 `COMMAND_REQUIRES_C317BDB_WORKTREE`，不能在当前树直接宣称复现。

## 5. 迁移决定（仅本模块）

不移动 `automorph/` 的活跃源码。未来时间目录只建立对 `c317bdb` tree、原始结果和报告的索引。`bin/`、`m5out/` 是当前存在但不在此历史快照中的生成物；在逐一比对命令/输入/输出前，全部 `UNKNOWN_DO_NOT_DELETE`。
