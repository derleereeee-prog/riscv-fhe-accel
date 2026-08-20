# 逐文件重审：PMUL / Barrett / ModAdd / Poly-MAC（2026-05-21～06-17）

> 状态：`IN_PROGRESS_NOT_A_STAGE_CONCLUSION`。历史快照 `c317bdb`，树 `pmul=143daba15c351a8cecff528fd62e30ee31799496`，共 **15** 文件、**62,569 B**。

## 1. 逐文件清单

| 路径 | blob | B | 已核对作用 | 当前状态 | 处置 |
|---|---|---:|---|---|---|
| `Makefile` | `3cb20e15` | 1,944 | 构建 VV/VS Barrett、ModAdd、Poly-MAC object 和两 benchmark | HEAD/工作树已改 | `UNKNOWN_DO_NOT_DELETE`；历史命令须取 blob |
| `PROGRESS_NOTE.md` | `94d676be` | 8,806 | Barrett 调试、gem5 崩溃、注入历史 | HEAD 未变 | 保留，历史过程证据 |
| `README.md` | `30e3297d` | 1,888 | active/backup 文件和 OpenFHE integration 说明 | HEAD 未变 | 保留 |
| `barrett_rvv.c/.h` | `c1006516` / `593804f6` | 2,183 / 1,114 | vector×vector 128-bit Barrett | HEAD/工作树已改 | `UNKNOWN_DO_NOT_DELETE`，活跃源不移动 |
| `barrett_scalar_rvv.c` | `ea33a9d0` | 2,745 | vector×scalar Barrett（ApproxModDown） | HEAD/工作树已改 | `UNKNOWN_DO_NOT_DELETE` |
| `modadd_rvv.c/.h` | `f8e79003` / `4c32ab92` | 3,214 / 492 | LMUL=m4 ModAdd/ModSub | HEAD/工作树已改 | `UNKNOWN_DO_NOT_DELETE` |
| `poly_mac_rvv.c/.h` | `61e8fa98` / `85a30882` | 2,556 / 688 | modular `acc += a*b` | HEAD 已改 | `UNKNOWN_DO_NOT_DELETE`; 后续专题覆盖 |
| `bench_barrett.c` | `d432b88e` | 5,070 | scalar/RVV、N/prime sweep、best-of-5 | HEAD 未变 | 保留，历史 microbenchmark 源 |
| `bench_poly_mac.c` | `0d7e973e` | 6,237 | scalar/RVV diagonal MAC、N/K sweep、best-of-5 | HEAD 已改 | `UNKNOWN_DO_NOT_DELETE` |
| `barrett_scalar_backup.c` | `fd0e3fb4` | 911 | 旧 scalar 实现 backup | HEAD 未变 | 保留，历史对照 |
| `test_barrett_rvv_backup.c` | `bd131c8c` | 17,517 | 小/大 prime、range、scalar-RVV agreement、benchmark | HEAD 未变 | 保留，正确性证据 |
| `test_mulhu_backup.c` | `b6e71930` | 7,204 | `vmulhu`、double-width shift、Barrett trace 单元验证 | HEAD 未变 | 保留，算术叶子证据 |

## 2. 已验证实现/证据关系

- VV Barrett 经 `mubintvecnat.h` 的 inline `ModMul`/`ModMulNoCheckEq` 路径注入；VS Barrett 针对 `ModMulEq(IntegerType)` 的 ApproxModDown 路径。二者不得混写为同一实现。
- 05-30 调试记录显示第一次 VS 注入命中错函数：实际调用 `ModMul` 而非 `ModMulEq`；随后改为 inline 委托。这一过程必须与最终修正说明共同保留。
- `test_barrett_rvv_backup.c` 和 `test_mulhu_backup.c` 都是 active benchmark 之前的验证资产，不能仅因文件名为 backup 删除。
- `bench_poly_mac.c` 在本阶段只是一般 BSGS-style 模拟；07-13 后的真实 FastKS/held-acc 专题不是其替代物，而是后继研究，应保留版本边界。

## 3. 性能数字的状态

06-06 修正报告确认：NTT scalar baseline 被污染，但 Barrett/ModAdd 本身未被该 NTT 注入污染；同时旧 OpenFHE 版本使历史 ModMul 3.34x 应修正为约 2.32x，旧 EvalAdd 4.01x 应修正为自动向量化基线下约 1x。故所有早期端到端表格必须标为 `HISTORICAL_SUPERSEDED_PERFORMANCE`; Barrett 正确性/实现/leaf benchmark 则保留为 `HISTORICAL_METHOD_EVIDENCE`。

## 4. 生成物与迁移决定

`pmul/bin/`、`pmul/m5out/` 和未跟踪的 `bench_barrett_fused.c` 均不在历史 tree；未闭合生成命令、输入和结果对应关系，全部 `UNKNOWN_DO_NOT_DELETE`。不得移动 `pmul/` 活跃代码；时间目录只保存历史 tree/blob、报告和结果映射。
