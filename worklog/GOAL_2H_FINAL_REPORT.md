# Goal 2H — Execute Ready Experiment Bundle Migration

## Executive result

`BUNDLE_MIGRATION_PARTIAL_PASS_WITH_ROLLBACK`

Four authorized bundles passed transactional staging, approved reference rewrites, integrity validation, and source-root removal. B2G-BAR was stopped at preflight and never mutated: the promoted analyzer `analysis/barrett/candidate_s/analyze_v13.py` hardcodes `research/ara_barrett_vminu_correction/runs`, and modifying promoted analysis is outside this goal. Its source root therefore remains in place and is classified as skipped/rolled back without a filesystem rollback requirement.

## Migration results

| Bundle | Result | Destination |
|---|---|---|
| B2G-MD | PASS | `archives/phase/2026-08-15/moddown_a2/experiment/` |
| B2G-MAC | PASS | `archives/phase/2026-08-15/modular_mac_m1/experiment/` |
| B2G-ILP | PASS | `archives/phase/2026-08-15/ntt_ilp/experiment/` |
| B2G-DEP | PASS | `archives/phase/2026-08-15/ntt_dependency/experiment/` |
| B2G-BAR | SKIPPED / ROLLED BACK | No destination created; old root retained |

The four successful bundles were copied and compared before removal of exactly their four old roots. Canonical NTT ILP and dependency reports remain at their existing archive locations and were updated only with approved portable links into the adjacent `experiment/` trees. No duplicate canonical reports were created.

## Link and integrity results

- Approved rewrite rows: 17; actual rewrites: 17.
- New broken live references: 0 for migrated bundles.
- Stale current references to removed old roots: 0.
- New machine-absolute live links: 0.
- Historical/provenance old paths remain only where intentionally preserved.
- The previously documented NTT ILP historical broken provenance was not invented or rewritten.
- Critical source/ELF hashes matched between pre-move files and staged targets; details are in `GOAL_2H_BUNDLE_INTEGRITY.tsv`.
- Frozen experiment evidence, source, ELF, dumps, logs, and observer RTL content was not rewritten. The only report-content changes were the approved portable outbound-link rewrites.

## Scope audit

No active application/source tree, promoted analysis, observer RTL, rebuild, rerun, detached worktree, or excluded bundle was modified. NTT closeout, Poly-MAC/FastKS, and Roofline remained untouched. No empty-directory cleanup or nearby-file cleanup was performed.

## Decision block

```text
GOAL 2H RESULT = BUNDLE_MIGRATION_PARTIAL_PASS_WITH_ROLLBACK
MODDOWN = PASS
MAC = PASS
NTT N1024 ILP = PASS
NTT DEPENDENCY = PASS
BARRETT CANDIDATE S = ROLLED_BACK / SKIPPED
BUNDLES PASSED = B2G-MD B2G-MAC B2G-ILP B2G-DEP
BUNDLES ROLLED BACK = B2G-BAR
NEW BROKEN LIVE REFERENCES = 0
STALE CURRENT REFERENCES = 0 (successful four; Barrett retained by design)
NEW MACHINE-ABSOLUTE REFERENCES = 0
FROZEN EVIDENCE CONTENT MODIFICATIONS = 0 (approved links only)
ACTIVE SOURCE MODIFICATIONS = 0
OBSERVER RTL MODIFICATIONS = 0
UNEXPECTED FILESYSTEM CHANGES = 0
DEFERRED BUNDLE CHANGES = 0
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
