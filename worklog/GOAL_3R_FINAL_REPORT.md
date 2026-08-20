# Goal 3R — Root Loose-File Consolidation Final Report

## Result

`ROOT_LOOSE_FILE_CONSOLIDATION_PASS`

Goal 3R classified all 17 root regular files. Ten authorized files were staged, hash-verified, reference-audited, and removed from their former root locations. Seven retained files have explicit root reasons; no file was deleted without a verified replacement, and no source or algorithm content was modified.

## Final locations

| Former root file | Final location | Why |
|---|---|---|
| `CANONICAL_ASSET_MAP.tsv` | `worklog/CANONICAL_ASSET_MAP.tsv` | Current navigation/reorganization metadata belongs in `worklog/`. |
| `CURRENT_PROJECT_MAP.tsv` | `worklog/CURRENT_PROJECT_MAP.tsv` | Current navigation/reorganization metadata belongs in `worklog/`. |
| `HANDOFF_HW_EXTENSION.md` | `worklog/HANDOFF_HW_EXTENSION.md` | Work-management, planning, or handoff record belongs in `worklog/`. |
| `PROJECT_REORGANIZATION_PLAN.md` | `worklog/PROJECT_REORGANIZATION_PLAN.md` | Current navigation/reorganization metadata belongs in `worklog/`. |
| `TODOlist.md` | `worklog/TODOlist.md` | Work-management, planning, or handoff record belongs in `worklog/`. |
| `barrett.patch` | `worklog/barrett.patch` | Exact historical patch retained under `worklog/`; no deletion or commit-binding claim. |
| `keyswitch_mul_rvv_plan.md` | `worklog/keyswitch_mul_rvv_plan.md` | Work-management, planning, or handoff record belongs in `worklog/`. |
| `research-plan-V0.1.md` | `worklog/research-plan-V0.1.md` | Work-management, planning, or handoff record belongs in `worklog/`. |
| `riscv64-toolchain.cmake` | `tools/toolchains/riscv64-toolchain.cmake` | Portable build configuration belongs under `tools/toolchains/`. |
| `schedule.md` | `worklog/schedule.md` | Work-management, planning, or handoff record belongs in `worklog/`. |
| `.gitignore` | `./` | Root Git ignore policy must remain at repository root. |
| `PROJECT_INDEX.md` | `./` | Canonical repository entry document remains at root. |
| `ARA_BARRETT_VMINU_CORRECTION_OPTIMIZATION.md` | `./` | Frozen Candidate-S relation is not proven; preserve pending provenance closure. |
| `ARA_BARRETT_VMINU_CORRECTION_OPTIMIZATION.md:Zone.Identifier` | `./` | Provenance sidecar stays with its frozen report. |
| `Ara_Barrett_Operator_Execution_Ledger_V11.xlsx` | `./` | Workbook-to-report binding is not proven; preserve pending provenance closure. |
| `Ara_Barrett_Operator_Execution_Ledger_V11.xlsx:Zone.Identifier` | `./` | Provenance sidecar stays with its frozen workbook. |
| `trace_hart_0.dasm` | `./` | 25.7 MB trace has no uniquely bound producer/ELF; preserve in place. |

## Integrity and references

- Staged-copy hash check: `10/10 PASS` before source removal.
- Post-migration target content: `9/10 BYTE_IDENTICAL`; `worklog/CURRENT_PROJECT_MAP.tsv` contains only the approved current-location/ownership rewrite.
- Current-link validation: Poly-MAC schedule link, project navigation, metadata paths, CMake toolchain parse, benchmark runner check, and `make -C standalone/benchmark -n all` all passed.
- Repository-wide basename scan: 33 matching files; 0 stale current root-path references, 0 unknown references. Remaining matches are historical literals, earlier migration metadata, or new-location references containing the same basename.
- New machine-absolute references: `0`. Permanent asset deletions: `0`; the ten verified former root pathnames were removed only after their relocated copies were validated.

## Root result

Root regular files changed from `17` to `7`: `.gitignore`, `PROJECT_INDEX.md`, the Barrett report/workbook and their sidecars, and the unbound `trace_hart_0.dasm`.

```text
GOAL 3R RESULT = ROOT_LOOSE_FILE_CONSOLIDATION_PASS
ROOT FILES CLASSIFIED = 17
FILES RELOCATED = 10
OLD SOURCE PATHNAMES REMOVED AFTER VERIFIED RELOCATION = 10
PERMANENT ASSET DELETIONS = 0
ROOT FILES RETAINED WITH EXPLICIT REASON = 7
STALE CURRENT ROOT-PATH REFERENCES = 0
UNKNOWN REFERENCES = 0
NEW MACHINE-ABSOLUTE REFERENCES = 0
CONTENT LOSS = 0
ALGORITHM/SOURCE MODIFICATIONS = 0
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
