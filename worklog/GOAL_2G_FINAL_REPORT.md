# Goal 2G — Experiment Evidence Consolidation Readiness

## Executive result

`EXPERIMENT_BUNDLES_PARTIALLY_READY`

All eight candidate trees now have bundle-level classifications, component roles, current writer/reader decisions, reference dispositions, archive targets, and concrete blockers. No physical migration was performed.

## Bundle decisions

| Bundle | Current role | Writer? | Proposed archive | Classification | Status |
|---|---|---:|---|---|---|
| ModDown A2 | frozen evidence; active app is elsewhere | NO | `archives/phase/2026-08-15/moddown_a2/experiment/` | READY_AS_WHOLE_BUNDLE | READY_AFTER_REWRITE_MAP |
| MAC M1 | frozen evidence; active app is elsewhere | NO | `archives/phase/2026-08-15/modular_mac_m1/experiment/` | READY_AS_WHOLE_BUNDLE | READY_AFTER_REWRITE_MAP |
| NTT N=1024 ILP | I4 historical artifacts and runner | NO | `archives/phase/2026-08-15/ntt_ilp/experiment/` | READY_AS_WHOLE_BUNDLE | READY |
| NTT dependency | frozen K0/H4 closure evidence | NO | `archives/phase/2026-08-15/ntt_dependency/experiment/` | READY_AS_WHOLE_BUNDLE | READY |
| NTT N=4096 closeout | frozen evidence plus layout-bound writer | YES | `archives/phase/2026-08-15/ntt_closeout/experiment/` | KEEP_IN_PLACE_LAYOUT_BOUND | KEEP_IN_PLACE |
| Barrett Candidate S | frozen Candidate S evidence | NO | `archives/phase/2026-07-27_to_08-10/barrett_candidate_s/experiment/` | READY_WITH_EXPLICIT_EXCLUSIONS | READY_AFTER_REWRITE_MAP |
| Poly-MAC/FastKS | active source/plans/scripts mixed with results | YES | phase archive experiment subtree | ACTIVE_WORKSPACE | DEFER |
| Roofline | active scripts/generated outputs/history mixed; ~7.0G | YES | roofline experiment subtree | MUST_SPLIT_BEFORE_ARCHIVE | DEFER |

## Evidence and ownership findings

- ModDown and MAC research trees contain frozen reports, source snapshots, ELFs, dumps, logs, checksums, recipes, and no current writer. Their writable apps and development runners are under `external_repos/ara/apps/`; whole-bundle archive is safe after reference rewrite validation.
- NTT ILP is frozen I4 evidence. Its source snapshot is unavailable and is explicitly not substituted with the current N=1024 app; this is a provenance limitation, not an archive blocker.
- NTT dependency’s reducer is frozen reference tooling because the canonical reducer was promoted to `analysis/ntt/dependency/`; observer RTL remains external.
- NTT closeout cannot move yet because `research/ara_ntt_final_closeout/scripts/run_all.sh` is still referenced by current navigation and writes into the tree. Internal relative layout itself is not the blocker.
- Barrett Candidate S can be archived as evidence with `__pycache__/` and scratch/generated caches excluded. Its `UNPROVEN_CURRENT_EQUIVALENCE` remains recorded and is not treated as a move blocker.
- Poly-MAC still has active source/plans/scripts that write logs alongside historical evidence; it requires a local ownership split.
- Roofline combines current scripts, generated `data/figures/logs`, and historical V5–V17 reports; whole-directory movement would move current writers and is explicitly deferred.

## Machine-readable records

- [GOAL_2G_EXPERIMENT_BUNDLE_MAP.tsv](GOAL_2G_EXPERIMENT_BUNDLE_MAP.tsv)
- [GOAL_2G_BUNDLE_COMPONENT_MAP.tsv](GOAL_2G_BUNDLE_COMPONENT_MAP.tsv)
- [GOAL_2G_BUNDLE_REFERENCE_MAP.tsv](GOAL_2G_BUNDLE_REFERENCE_MAP.tsv)
- [GOAL_2G_ARCHIVE_PLAN.tsv](GOAL_2G_ARCHIVE_PLAN.tsv)
- [GOAL_2G_BLOCKER_MAP.tsv](GOAL_2G_BLOCKER_MAP.tsv)

Internal bundle-relative references are marked `rewrite_needed=NO` when layout is preserved. External current navigation references are enumerated for the later migration transaction; no historical metadata was rewritten.

## Integrity and size awareness

Measured logical sizes: Barrett 189M/110 files; ModDown 520K/19; MAC 396K/19; NTT ILP 20M/41; NTT dependency 114M/9; NTT closeout 891M/165; Poly-MAC 3.4M/153; Roofline 7.0G/2084. Generated-heavy areas are Barrett runs, NTT closeout runs, and Roofline data/figures/logs. Size alone was not used as a blocker. Canonical ELF/log/CSV artifacts are treated as evidence, not disposable build trash.

## Final decision

```text
GOAL 2G RESULT = EXPERIMENT_BUNDLES_PARTIALLY_READY
MODDOWN BUNDLE = READY_AS_WHOLE_BUNDLE / READY_AFTER_REWRITE_MAP
MAC BUNDLE = READY_AS_WHOLE_BUNDLE / READY_AFTER_REWRITE_MAP
NTT N1024 ILP BUNDLE = READY_AS_WHOLE_BUNDLE
NTT DEPENDENCY BUNDLE = READY_AS_WHOLE_BUNDLE
NTT N4096 CLOSEOUT BUNDLE = KEEP_IN_PLACE_LAYOUT_BOUND
BARRETT CANDIDATE S BUNDLE = READY_WITH_EXPLICIT_EXCLUSIONS
POLY-MAC BUNDLE = ACTIVE_WORKSPACE
ROOFLINE BUNDLE = MUST_SPLIT_BEFORE_ARCHIVE
READY BUNDLES = B2G-MD B2G-MAC B2G-ILP B2G-DEP B2G-BAR
DEFERRED BUNDLES = B2G-CLOSE B2G-POLY B2G-ROOF
BLOCKED BUNDLES = NONE
ACTIVE WORKSPACE BUNDLES = B2G-POLY B2G-ROOF
CURRENT WRITER CONFLICTS = B2G-CLOSE-WRITER B2G-POLY-MIXED B2G-ROOF-MIXED
UNRESOLVED LIVE REFERENCES = 0 unenumerated; planned rewrites are recorded
PHYSICAL BUNDLE MOVES = 0
DELETIONS = 0
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
