# Goal 3C — gem5 Source/Result Provenance Closure & Consolidation

## Executive result

`GEM5_CONSOLIDATION_PARTIAL`

Goal 3C 完成了 gem5 源身份、结果族和读写关系闭环，但没有强行搬迁结果。17 个 gem5 结果族全部分类；只有一个历史族达到 `PROVENANCE_CLOSED`，但项目没有可验证的 May 2026 archive taxonomy，因此迁移仍延后。其余结果保留在原位，符合 provenance safety 要求。

## Source identity

`gem5-model/` 不是嵌套 Git 仓库，而是项目根 Git 的受控源码，当前文件与 root commit `dbbb8f2d` 匹配，目录本身 clean。身份为 `CANONICAL_GEM5_SOURCE`，不得移动或删除。历史日志确认外部 gem5 binary 为 v24.1.0.2（binary CLI 本身不提供可用 `--version` 输出），外部 binary 未修改。

已建立当前入口：[tools/gem5/run_gem5.sh](../tools/gem5/run_gem5.sh)。`--check` 已通过；`--run` 要求新的 `--run-id`，默认只写 `runs/development/gem5/<run-id>/`，打印 model hashes、config、workload 和 output root，并拒绝覆盖旧输出。没有执行 simulation。

## Result families

完整清单见 [GOAL_3C_GEM5_RESULT_FAMILY_MAP.tsv](GOAL_3C_GEM5_RESULT_FAMILY_MAP.tsv) 和 [GOAL_3C_GEM5_PROVENANCE_MAP.tsv](GOAL_3C_GEM5_PROVENANCE_MAP.tsv)。

```text
TOTAL RESULT FAMILIES = 17
PROVENANCE CLOSED = 1       (G11 Automorph 2026-05-21 log)
PROVENANCE PARTIAL PRESERVE = 8
CURRENT DEVELOPMENT OUTPUT = 4
REBUILDABLE NONCANONICAL = 2
ORPHAN PRESERVE = 2
```

`gem5-results/` 的 neural-net RVV/scalar 日志、根 `logs/gem5_*.log`、根 `m5out/`、四个 `results/cfg*`、两组 sensitivity、2026-07 pre-extension baseline，以及所有明确的 nested `m5out` 都已逐族登记。`results/` 未发现非 gem5 格式的已绑定子树；其 cfg/sensitivity/pre-extension 部分按 gem5-owned 但 provenance partial/orphan 处理，未将整个根目录重命名或清空。

## Current writers and m5out

当前 legacy writers 明确为：

- `automorph/Makefile`
- `benchmark/Makefile`
- `pmul/Makefile`

它们的 gem5 run target 不带 `-d`，会写本地 `m5out/`。因此根 `m5out/` 以及对应 nested `m5out` 不能在本 Goal 迁移。这个 blocker 已记录，不通过猜测改 Makefile 或重跑实验解决。未来新实验必须使用 `tools/gem5/run_gem5.sh`。

详细关系见 [GOAL_3C_GEM5_WRITER_READER_MAP.tsv](GOAL_3C_GEM5_WRITER_READER_MAP.tsv)。

## Migration and safety

```text
HISTORICAL FAMILIES MIGRATED = 0
FILES MOVED = 0
BYTES MOVED = 0
FILES DELETED AS CLEANUP = 0
PROVENANCE-PARTIAL EVIDENCE DELETIONS = 0
ORPHAN EVIDENCE DELETIONS = 0
BENCHMARK REPLAY = 0
GEM5 SOURCE MODIFICATIONS = 0
```

G11 虽然 provenance closed，但因为现有 archive taxonomy 没有 `2026-05-21_to_06-17` 目录，按规范 `DEFER_NO_TAXONOMY`，不自创新 archive root。结果族 archive 计划见 [GOAL_3C_GEM5_ARCHIVE_PLAN.tsv](GOAL_3C_GEM5_ARCHIVE_PLAN.tsv)，执行记录见 [GOAL_3C_GEM5_MIGRATION_LOG.tsv](GOAL_3C_GEM5_MIGRATION_LOG.tsv)。

新增 live broken references = 0；新增 machine-absolute references = 0。历史日志中的 `/home/derleere/gem5.opt` 和旧命令行保留为历史 literal，不是本 Goal 新增。

## Final decision block

```text
GOAL 3C RESULT = GEM5_CONSOLIDATION_PARTIAL
GEM5 MODEL ROLE = CANONICAL_GEM5_SOURCE
GEM5 MODEL IDENTITY = root Git dbbb8f2d; main/caches/func_units hashes captured
GEM5 MODEL DIRTY STATE = CLEAN for gem5-model files

CURRENT GEM5 WORKFLOW = tools/gem5/run_gem5.sh
CURRENT GEM5 OUTPUT ROOT = runs/development/gem5/<run-id>/

TOTAL RESULT FAMILIES = 17
PROVENANCE CLOSED = 1
PROVENANCE PARTIAL PRESERVE = 8
CURRENT DEVELOPMENT = 4
REBUILDABLE NONCANONICAL = 2
ORPHAN PRESERVE = 2

GEM5-RESULTS STATUS = retained; partial provenance
M5OUT STATUS = retained; current legacy writers explicitly blocked
RESULTS/ GEM5 PORTION STATUS = all identified subtrees classified; no blanket move

HISTORICAL FAMILIES MIGRATED = 0
HISTORICAL FAMILIES DEFERRED = 17 (including one closed family lacking taxonomy)

FILES MOVED = 0
BYTES MOVED = 0
FILES DELETED AS CLEANUP = 0

NEW BROKEN LIVE REFERENCES = 0
NEW MACHINE-ABSOLUTE REFERENCES = 0
GEM5 SOURCE MODIFICATIONS = 0
PROVENANCE-PARTIAL EVIDENCE DELETIONS = 0
ORPHAN EVIDENCE DELETIONS = 0
BENCHMARK REPLAY = 0

NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
