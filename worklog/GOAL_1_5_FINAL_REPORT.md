# Goal 1.5 Closure Report — Observer, Document, Script, and Migration Design Audit

Date: 2026-08-17  
Scope: 2026-07-07–2026-08-10 baseline, Poly-MAC/FastKS, Roofline/Barrett, plus the 2026-08-15 NTT/ModDown/MAC convergence records needed to close dependencies.

## Executive conclusion

**READY_FOR_PARTIAL_GOAL_2**

Goal 1.5 is complete as an observation-and-design phase. No source tree, checkout, observer, script, report, ELF, log, or generated result was moved, renamed, deleted, deduplicated, rebuilt, regenerated, or modified. Goal 2 may proceed only for independently validated archive/document units; active experiment relocation remains blocked by the scoped blockers below.

The original Goal 1 design inputs are at the project root: `PROJECT_REORGANIZATION_PLAN.md`, `CURRENT_PROJECT_MAP.tsv`, and `CANONICAL_ASSET_MAP.tsv`. They are inputs, not migration instructions. Historical MOVE MATRIX entries were not executed mechanically.

## Produced closure metadata

- `worklog/OBSERVER_CAPABILITY_MAP.tsv`: 35 observer/capability rows, including NTT dependency, NTT hardware closure, Barrett V5–V17 generations, VLSU/WB, VRF delivery, E7 closure, and generic testbench.
- `worklog/SCRIPT_CAPABILITY_MAP.tsv`: 17 active or historical script/tool rows with inputs, outputs, environment, path assumptions, consumers, and migration scope.
- `worklog/DOCUMENT_RELATION_MAP.tsv`: 20 canonical/supporting document rows with semantic relations and literal path sensitivity.
- `worklog/ATOMIC_MIGRATION_MAP.tsv`: 12 exact file-level design rows. All are BLOCKED or design-only; no wildcard or multi-root READY row exists.
- `worklog/MIGRATION_BLOCKER_MAP.tsv`: 10 scoped blockers with affected capability, exact paths, migration IDs, missing evidence, and whether unrelated work may proceed.

The current read-only link scan finds 261 Markdown files, 501 local Markdown links, and 40 literal targets that are absent. A broader path scan found approximately 1,240 path-like references under report/research/worklog. The 40 broken targets remain explicitly scoped to their owning historical unit or B006/B007; they were not silently repaired.

Representative broken literals include the V16/S3-G6 assembly and ELF paths, V15/V16/V17 data CSVs and analyzer scripts, older NTT refactor CSVs, and legacy hardware-baseline references such as `report/legacy_software/REPORT_2026-06-06_BASELINE_FIX.md`. These are evidence links requiring per-unit resolution, not permission to guess or rewrite history.

## Capability and observer closure

The canonical/specialized observer families are:

- NTT dependency v1: lifecycle generation + lane + scoreboard identity; operand delivery closes at roughly 1–2 cycles, while stable producer opcode/FU-accept boundaries remain unresolved.
- NTT hardware closure v1: specialized stage/lane/FU observation.
- Barrett V8: exact UID/direct-edge identity.
- Barrett V9: direct RAW dependency trace.
- Barrett V12: cadence, request/queue, and sampled release behavior.
- Barrett V6c: VLSU/VSTU precedence and writeback/consume graph.
- Barrett V6a generations: physical VRF/grant/queue experiments, retained as historical specialized evidence; strict V6a.5e and V6a.7a failures are not canonical.
- Generic `ara_tb_verilator.sv`: generic harness entry, not a substitute for versioned observers.

## Barrett evolution reconstructed

The meaningful lineage contains 17 named generations/families: V5 signal/static identity; V6/V6a physical-chain, grant, queue, and calibration attempts; V6b dynamic UID; V6c execution precedence; V6d resource capacity audit; V7 critical-path attribution; V8 exact UID correction; V9 exact RAW edges; V10 operand gating; V11 steady-state timeline; V12 launch cadence; V13 bounded cross-group overlap; V14 software counterfactual; V15 structured pipeline; V16 group-count closure; and V17 rolling-refill regression. V6a.5e and V6a.7a strict closures are explicitly failed/invalid or superseded where their observer scope failed; V6a.7a-r1 is the specialized passing E7 closure. V14–V16 are valid supporting counterfactuals, while V17 is historical regression evidence.

The canonical evidence roles are: V8 for identity, V9 for direct dependency, V12 for cadence, V6c for memory/writeback precedence, and `research/ara_barrett_vminu_correction/RESULTS.md` for Candidate S performance. V6a.5e/V6a.7a remain failed or invalid experiments with historical value; V14–V17 are supporting counterfactual/late-phase records, not replacements for Candidate S.

## Document and script relation findings

Relations are semantic and literal separately. The current relation map records 94 non-empty semantic/document edges across 20 documents; unresolved relations are represented explicitly in row fields rather than inferred. “Supersedes” is used only where a later observer or report corrected an earlier interpretation (for example V8 correcting V6b direct-edge interpretation). Path-sensitive reports and scripts retain exact source, data, ELF, and working-directory dependencies in the maps. The scripts show that Roofline and Candidate S runners depend on toolchain/environment roots; NTT post-processors depend on closeout-relative layouts; ModDown and MAC currently have no canonical reproducible runner.

## Canonical capability summary

| capability | canonical source | canonical observer | canonical run/analysis entry point | canonical document |
|---|---|---|---|---|
| Barrett Candidate S | `research/ara_barrett_vminu_correction` | V8 UID + V12 cadence specialized observers | `run_ab.sh` / `analyze_v13.py` | `research/ara_barrett_vminu_correction/RESULTS.md` |
| NTT N=1024 | `research/ara_ntt_cross_butterfly_ilp` | NTT hardware-closure v1 specialized | `run_staircase.sh` / `summarize.py` | `archives/phase/2026-08-15/ntt_ilp/RESULTS.md` |
| NTT N=4096 | `research/ara_ntt_final_closeout` | NTT dependency-closure v1 + hardware-closure v1 | `scripts/run_all.sh` / `verify_closeout.py` | `archives/phase/2026-08-15/ntt_closeout/README.md` |
| ModDown | `research/ara_moddown_full_branchless_v2` | generic Ara harness only; no specialized canonical observer | no canonical runner; manual build evidence | `research/ara_moddown_full_branchless_v2/RESULTS.md` |
| Modular MAC | `research/ara_modular_mac_full_branchless_v1` | generic Ara harness only; no specialized canonical observer | no canonical runner; manual build evidence | `research/ara_modular_mac_full_branchless_v1/RESULTS.md` |
| Poly-MAC / FastKS | `research/poly_mac` | generic Ara harness plus direct-kernel measurement | direct-kernel experiment scripts | `archives/phase/2026-07-13_to_07-18/poly_mac/STAGE_CONCLUSIONS.md` |
| Ara2 baseline | `report/hardware_baseline` and `report/hardware_analysis` | `ara_tb_verilator.sv` plus phase-specific observers | phase benchmark scripts | `archives/phase/2026-07-07_to_07-12/ara2_baseline/ARA2_BENCH_SYNTHESIS_AND_EXTENSION_CANDIDATES.md` |
| Roofline | `report/roofline_ara_fhe` | V8/V12 Barrett observers and V2 signal audit | `run_roofline_v2.sh` / `validate_roofline_v2.py` | `archives/phase/2026-07-27_to_08-10/roofline_barrett/ARA_FHE_ROOFLINE_V2.md` |
| Observer methodology | `external_repos/ara/hardware/tb` and versioned analysis scripts | capability-specific specialized observers | reducer/validator named in observer map | `report/roofline_ara_fhe/ROOFLINE_V2_SIGNAL_AND_DATA_AUDIT.md` |

## Migration readiness and scoped blockers

Independent historical-document archival can be prepared after a per-file link/hash check. Active Barrett, ModDown, MAC, and observer moves cannot be approved until B001–B010 evidence is resolved as applicable. The highest-risk blockers are source→ELF binding (B003), multi-root script contracts (B005), path-sensitive links (B006), and missing reproducible ModDown/MAC runners (B010). B004 and B009 limit observer consolidation but do not invalidate the specialized reports.

The exact atomic rows identify pre-move validation, post-move validation, rollback, and blocker IDs. No row authorizes execution in this phase.

## Remaining UNKNOWN_DO_NOT_DELETE items

Any unlisted run directory, detached worktree, generated ELF/log tree, root TODO/patch file, or observer variant lacking a source/hash/consumer contract remains UNKNOWN_DO_NOT_DELETE. It must be added to a future scoped map before any physical move. Evidence confirms one canonical Ara checkout at `external_repos/ara` and one canonical OpenFHE checkout at `openfhe-development`; Ara also has a dirty detached linked historical worktree at `.worktrees/ara-roofline-v2-baseline`, which is not designated canonical and is explicitly covered by B001. No duplicate canonical source mirror was created.

## Stop condition

All required Goal 1.5 maps and the final report are present and schema-checked. The next authorized action is a separately approved Goal 2 partial migration using only rows whose blockers and path closure have been resolved.
