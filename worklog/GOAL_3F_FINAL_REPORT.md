# Goal 3F — Cross-Project Reproduction Checkpoint

## Executive result

`REPRODUCTION_CHECKPOINT_PARTIAL`

本 checkpoint 实际执行了 archive analyzer、Ara archived ELF replay、OpenFHE compile/link、gem5 runner smoke 和五个 legacy build dry-run。没有修改算法、observer RTL 或 archived evidence；所有新验证输出位于 `runs/validation/goal3f/`。

## Case results

| Case | Result | Evidence |
|---|---|---|
| R01 Roofline | `ARCHIVE_SEMANTIC_PASS` | 13/13 formal rows，重新生成 point table |
| R02 Barrett Candidate S | `ARCHIVE_SEMANTIC_PASS` | 83,457 / 68,610 / 14,847 全部 MATCH；没有声称 current-source exact replay |
| R03 NTT4096 H4 | `DEFERRED_WITH_EXPLICIT_BLOCKER` | current source、H4 source 和 ELF 均 hash MATCH，但当前 Verilator 对相同 ELF 在 180 秒内未完成，未声称 cycle replay |
| R04 ModDown A2 | `EXACT_REPLAY_PASS` | archived A2 ELF 实际运行，`SUCCESS`，33,811 hw-cycles |
| R05 Modular MAC M1 | `EXACT_REPLAY_PASS` | archived M1 ELF 实际运行，`SUCCESS`，20,147 hw-cycles |
| R06 FastKS | `DEFERRED_WITH_EXPLICIT_BLOCKER` | current ELF 实际启动但 120 秒内未完成；没有编造 cycle anchor |
| R07 OpenFHE | `BUILD_RESOLUTION_PASS` | 四个 prefix 均完成 CMake configure、compile、link：4/4 |
| R08 gem5 | `DEFERRED_WITH_EXPLICIT_BLOCKER` | runner check PASS，实际 gem5 启动并写出 config，但 120 秒内未结束且 stats 为空 |
| R09 legacy build | `BUILD_RESOLUTION_PASS` | `ntt/ pmul/ automorph/ decomp/ benchmark/` 的 `make -n all`：5/5 PASS |

## Cycle comparison

```text
Barrett: 83457 -> 68610, delta 14847, MATCH
NTT4096 H4: expected forward 359329, actual NOT OBSERVED
ModDown A2: 33811 -> 33811, MATCH
MAC M1: 20147 -> 20147, MATCH
```

R04/R05 的 current source hash 与 archived source hash 一致，但本次 current rebuild 在最后 `llvm-objdump` 路径缺失处失败；因此 exact replay 结论来自未经修改的 archived ELF 实际运行，而不是把新编译 ELF 冒充历史 ELF。失败原因已记录，未修复。

## Safety state

- archived evidence modifications: 0
- algorithm modifications: 0
- observer RTL modifications: 0
- legacy source moves: 0
- worktree deletions: 0
- benchmark sweep/replay: 0
- source identity/config/hash records: complete in `GOAL_3F_IDENTITY_CHECK.tsv`

R03、R06、R08 的阻塞均是运行环境/终止性问题，不通过猜测或修改 source 解决。所有失败与超时均保留原始日志和 output path。

详细文件：

- `GOAL_3F_REPRO_CASE_MAP.tsv`
- `GOAL_3F_IDENTITY_CHECK.tsv`
- `GOAL_3F_EXECUTION_RESULTS.tsv`
- `GOAL_3F_CYCLE_COMPARISON.tsv`
- `GOAL_3F_ARCHIVE_READABILITY.tsv`
- `GOAL_3F_FAILURE_MAP.tsv`

```text
GOAL 3F RESULT = REPRODUCTION_CHECKPOINT_PARTIAL
R01 ROOFLINE = ARCHIVE_SEMANTIC_PASS
R02 BARRETT = ARCHIVE_SEMANTIC_PASS
R03 NTT4096 = DEFERRED_WITH_EXPLICIT_BLOCKER
R04 MODDOWN = EXACT_REPLAY_PASS
R05 MAC = EXACT_REPLAY_PASS
R06 FASTKS = DEFERRED_WITH_EXPLICIT_BLOCKER
R07 OPENFHE = 4/4 BUILD_RESOLUTION_PASS
R08 GEM5 = DEFERRED_WITH_EXPLICIT_BLOCKER
R09 LEGACY BUILD = 5/5 BUILD_RESOLUTION_PASS
EXACT CYCLE REPLAYS PASSED = R04 R05
FUNCTIONAL REPLAYS PASSED = 0
ARCHIVE SEMANTIC CHECKS PASSED = R01 R02
DEFERRED CASES = R03 R06 R08
FAILED CASES = 0
NTT4096 EXPECTED / ACTUAL = 359329 / NOT_OBSERVED
MODDOWN EXPECTED / ACTUAL = 33811 / 33811
MAC EXPECTED / ACTUAL = 20147 / 20147
BARRETT HISTORICAL 83457/68610 = MATCH
ROOFLINE 13 FORMAL ROWS = PASS
OPENFHE PREFIX CHECKS = 4/4
GEM5 SMOKE = LAUNCHED_BUT_DEFERRED
SAFE TO BEGIN LEGACY MIGRATION = NO
SAFE TO BEGIN WORKTREE CLEANUP = NO
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
