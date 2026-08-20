# Goal 3E — Legacy Source Responsibility & Reference Ownership Closure

## Result

`LEGACY_SOURCE_OWNERSHIP_PASS`

七个 legacy root、root `scripts/` 和三个 reference root 已逐项分类；当前 reader/writer、构建依赖、输出写入点和 successor 均有记录。legacy source 本轮没有移动，没有 benchmark replay，也没有修改 active source。

## Legacy responsibility closure

| Root | Classification | Future action | Key evidence |
|---|---|---|---|
| `ntt/` | `MIXED_ACTIVE_HISTORICAL` | `ARCHIVE_AFTER_REPRO_CHECKPOINT` | standalone RVV NTT + benchmark object reader；`make -n all` PASS |
| `pmul/` | `MIXED_ACTIVE_HISTORICAL` | `SPLIT_ACTIVE_HISTORICAL` | Barrett/ModAdd/Poly-MAC；legacy `run_bench*` writes `pmul/m5out` |
| `automorph/` | `MIXED_ACTIVE_HISTORICAL` | `SPLIT_ACTIVE_HISTORICAL` | precomp/scalar/RVV source；legacy gem5 targets write `automorph/m5out` |
| `decomp/` | `CURRENT_SUPPORTING_SOURCE` | `KEEP_ROOT_ACTIVE` | current benchmark/OpenFHE override object readers；`make -n all` PASS |
| `benchmark/` | `MIXED_ACTIVE_HISTORICAL` | `SPLIT_ACTIVE_HISTORICAL` | current Makefile consumes three OpenFHE prefixes and four kernel roots；also legacy gem5 targets |
| `hardware_baseline/` | `EXPERIMENT_HARNESS` | `ARCHIVE_AFTER_REPRO_CHECKPOINT` | method docs, Ara batch scripts, logs/results; no synthesis executed |
| `example-ofhe-app/` | `REFERENCE_IMPLEMENTATION` | `REFERENCE_ONLY` | no current script reader; read-only CMake check reaches existing CMP0004 whitespace error |
| `scripts/` | `SUPERSEDED_PRESERVE` | `KEEP_ROOT_ACTIVE` | root is empty; no writer/reader exists |

`tools/gem5/run_gem5.sh` and `tools/openfhe/env.sh` are the successors for new workflows. Legacy Makefiles remain untouched because they still have active build coupling and output writers.

## Reference migration

The following physically migrated after copy, count, byte and per-file SHA-256 identity validation:

- `ISA_reference/` → `references/isa/`: 104 files, 11,372,354 bytes.
- `reference-paper/` → `references/papers/`: 6 files, 10,731,474 bytes.

No current executable reader or writer was found; internal relative links remain valid. Nested `riscv-vector-primer/.git` metadata was preserved. `paper/draft_main.tex` was deliberately not moved: its authoring/reader workflow is not closed, so it is retained as `SUPERSEDED_PRESERVE`, not guessed into `references/`.

## Validation and safety

- `make -n all`: `ntt`, `pmul`, `automorph`, `decomp`, `benchmark` all PASS.
- Example CMake configure: blocked by pre-existing `CMP0004` leading/trailing whitespace in link item; no file changed.
- Legacy source moves: 0.
- Active source modifications: 0.
- Benchmark replay: 0.
- Synthesis: 0.
- New broken live references: 0.
- New machine-absolute references: 0.
- Unknown components: 0; unresolved paper workflow is explicitly preserved and recorded as a blocker, not deleted.

Evidence maps:

`GOAL_3E_LEGACY_SOURCE_MAP.tsv`, `GOAL_3E_LEGACY_DEPENDENCY_MAP.tsv`, `GOAL_3E_SCRIPT_ROLE_MAP.tsv`, `GOAL_3E_REFERENCE_MAP.tsv`, `GOAL_3E_REFERENCE_MIGRATION_LOG.tsv`, `GOAL_3E_FUTURE_ACTION_MAP.tsv`.

```text
GOAL 3E RESULT = LEGACY_SOURCE_OWNERSHIP_PASS
NTT = MIXED_ACTIVE_HISTORICAL
PMUL = MIXED_ACTIVE_HISTORICAL
AUTOMORPH = MIXED_ACTIVE_HISTORICAL
DECOMP = CURRENT_SUPPORTING_SOURCE
BENCHMARK = MIXED_ACTIVE_HISTORICAL
HARDWARE_BASELINE = EXPERIMENT_HARNESS
EXAMPLE-OFHE-APP = REFERENCE_IMPLEMENTATION
ROOT SCRIPTS = SUPERSEDED_PRESERVE
REFERENCE DIRECTORIES = references/isa and references/papers; paper/ preserved
REFERENCE FILES MIGRATED = 110
REFERENCE BYTES MIGRATED = 22103828
LEGACY SOURCE MOVES = 0
CURRENT LEGACY GEM5 WRITERS = pmul/Makefile; automorph/Makefile; benchmark legacy targets
MIXED ACTIVE/HISTORICAL ROOTS = ntt pmul automorph benchmark hardware_baseline
UNKNOWN COMPONENTS = 0
NEW BROKEN LIVE REFERENCES = 0
NEW MACHINE-ABSOLUTE REFERENCES = 0
ACTIVE SOURCE MODIFICATIONS = 0
BENCHMARK REPLAY = 0
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
