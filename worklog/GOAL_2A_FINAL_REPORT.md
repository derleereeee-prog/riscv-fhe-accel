# Goal 2A — Safe Archive Migration Readiness Closure

Date: 2026-08-17

## Executive decision

**ARCHIVE_BATCH_READY**

This Goal 2A produced only new metadata. No file or directory was moved, renamed, deleted, copied into a target, rebuilt, regenerated, or rewritten. The first archive batch is mechanically specified for Goal 2B.

The canonical archive convention for this batch is:

`archives/phase/<phase>/<capability>/<file>`

Generated ELFs, dumps, logs, CSVs, scripts, source trees, and observer RTL remain at their current paths. Only the seven listed report files are READY.

## Ready units

| migration | old path | new path | why safe | rewrites | validation | rollback |
|---|---|---|---|---:|---|---|
| M004 | `research/ara_ntt_final_closeout/README.md` | `archives/phase/2026-08-15/ntt_closeout/README.md` | 20 outbound and 3 inbound references are enumerated; all live targets exist; hash frozen | 22 | SHA256, target existence, all listed replacements, sibling M005 link | restore old path and reverse 22 replacements |
| M005 | `research/ara_ntt_final_closeout/AUDIT.md` | `archives/phase/2026-08-15/ntt_closeout/AUDIT.md` | 4 outbound and 2 inbound references are closed; README moves in the same batch | 4 | SHA256, verifier/run-tree paths, same-batch sibling, inbound links | restore old path and reverse 4 replacements |
| M006 | `research/ara_ntt_cross_butterfly_ilp/RESULTS.md` | `archives/phase/2026-08-15/ntt_ilp/RESULTS.md` | 6 outbound and 3 inbound references are closed; one pre-existing broken S3 provenance reference is explicitly preserved | 8 | SHA256, five live targets, historical-broken disposition, inbound links | restore old path and reverse 8 replacements |
| M007 | `research/ara_ntt_dependency_closure/FINAL_REPORT.md` | `archives/phase/2026-08-15/ntt_dependency/FINAL_REPORT.md` | Observer v1 identity remains exact and specialized; 10 outbound and 3 inbound references are closed | 13 | SHA256, observer hash/path, all artifact paths, inbound links | restore old path and reverse 13 replacements |
| M010 | `research/poly_mac/STAGE_CONCLUSIONS.md` | `archives/phase/2026-07-13_to_07-18/poly_mac/STAGE_CONCLUSIONS.md` | No outbound path links; 5 inbound consumers are enumerated and 4 require rewrite | 4 | SHA256 and INDEX/SCHEDULE/plan consumer checks | restore old path and reverse 4 replacements |
| M011 | `report/hardware_analysis/ARA2_BENCH_SYNTHESIS_AND_EXTENSION_CANDIDATES.md` | `archives/phase/2026-07-07_to_07-12/ara2_baseline/ARA2_BENCH_SYNTHESIS_AND_EXTENSION_CANDIDATES.md` | No outbound path links; 5 inbound consumers are enumerated and 4 require rewrite | 4 | SHA256 and baseline/Poly-MAC consumer checks | restore old path and reverse 4 replacements |
| M012 | `report/roofline_ara_fhe/ARA_FHE_ROOFLINE_V2.md` | `archives/phase/2026-07-27_to_08-10/roofline_barrett/ARA_FHE_ROOFLINE_V2.md` | Six report/data/image outbound links and five inbound consumers have exact dispositions | 10 | SHA256, all report/data/SVG targets, inbound links | restore old path and reverse 10 replacements |

The authoritative row-level data is in [GOAL_2A_ARCHIVE_READINESS.tsv](/home/derleere/NTT-RVV-project/worklog/GOAL_2A_ARCHIVE_READINESS.tsv).

## Blocker reductions

- B001 (dirty Ara checkout/worktree): downgraded to `NOT_APPLICABLE_TO_MOVE` for M007. The exact observer path and hash remain unchanged; no source checkout moves.
- B004 (observer contract incompatibility): downgraded to `SOFT_LIMITATION` for M007. Goal 2B does not unify observer families.
- B005 (multi-root scripts): downgraded to `NOT_APPLICABLE_TO_MOVE` for M012. Scripts and data are not moved.
- B006 (path-sensitive links): no longer blocks these seven units. Every live path-sensitive reference has an exact replacement in the rewrite map.
- B007 (generated-product provenance): downgraded to `SOFT_LIMITATION` for all affected units. Artifacts stay at their old paths and historical provenance caveats are not strengthened.

The full pairwise reassessment is in [GOAL_2A_BLOCKER_REASSESSMENT.tsv](/home/derleere/NTT-RVV-project/worklog/GOAL_2A_BLOCKER_REASSESSMENT.tsv).

## Link closure

- Candidate documents examined: 7
- Outbound references recorded: 46
- Inbound references recorded: 26
- Total reference-map rows: 72
- Exact rewrites required: 65
- Historical broken references: 1
- New unresolved references after the proposed dispositions: **0 for every READY unit**

The one historical broken reference is M006's `ara_ntt_branchless_correction/runs/v1_20260814/S3`; it was already absent, is explicitly classified as `BROKEN_HISTORICAL_REFERENCE`, and has no invented replacement.

The complete map is in [GOAL_2A_LINK_REWRITE_MAP.tsv](/home/derleere/NTT-RVV-project/worklog/GOAL_2A_LINK_REWRITE_MAP.tsv). Metadata records retain old paths as historical identity records and are not treated as live links.

## Readiness evidence

All seven hashes were recomputed against the current files and matched the frozen SHA256 values in the readiness table. Every readiness row has an exact old path, exact new path, exact rewrite count, exact validation, and exact rollback. No wildcard, `TBD`, guessed target, or multi-root destination occurs in a READY row.

The NTT N=4096 README/AUDIT pair is treated as a coordinated document batch because M005's `README.md` sibling reference remains valid only when both files move together. No generated product or script is included in that batch.

## Deferred and blocked units

None of the seven Goal 2A candidates is deferred or blocked.

Active Barrett (M001–M003), ModDown (M008), and Modular MAC (M009) remain outside this goal and retain their original blocked status. Their source-to-ELF and runner issues were not investigated or weakened.

## Final decision block

```text
GOAL 2A RESULT = ARCHIVE_BATCH_READY

READY MIGRATIONS:
M004 M005 M006 M007 M010 M011 M012

DEFERRED:
none

BLOCKED:
none within the Goal 2A candidate batch

NEW UNRESOLVED REFERENCES = 0 for every READY unit

PHYSICAL FILE CHANGES = NONE

NEXT AUTHORIZED STEP = Goal 2B physical execution of READY rows only
```

