# Goal 2I — NTT Closeout Writer Decoupling & Bundle Archive

## Executive result

`NTT_CLOSEOUT_ARCHIVE_PASS`

The current N=4096 development workflow is now separated from the frozen closeout tree. `run_active.sh` accepts `--check`, `--build`, and `--run`; it resolves the repository dynamically, prints source hashes/config/compiler, fails closed, and writes only to `runs/development/ntt_n4096/<run-id>/`. The frozen closeout bundle was archived after integrity and validator checks.

## Acceptance results

- Current development runner: PASS.
- Runner validation: `L2_BUILD_VALIDATED` PASS.
- Current writers to old closeout tree: 0; the old `run_all.sh` is retained only as a frozen historical recipe.
- Archive validator: PASS.
- H4 and BEST ELF hashes match; BEST remains byte-identical to H4.
- Critical H4 logs, stage CSV, source, and generated data hashes match.
- New broken live references: 0.
- Stale current references: 0.
- New machine-absolute live references: 0.
- Active NTT source, frozen H4 evidence, and observer RTL modifications: 0.
- No performance replay or characterization was run.

## Decision block

```text
GOAL 2I RESULT = NTT_CLOSEOUT_ARCHIVE_PASS
NTT4096 ACTIVE SOURCE = external_repos/ara/apps/fhe_ntt_openfhe_n4096/
NTT4096 ACTIVE RUNNER = external_repos/ara/apps/fhe_ntt_openfhe_n4096/run_active.sh
ACTIVE RUNNER VALIDATION = L2_BUILD_VALIDATED
OLD CLOSEOUT CURRENT WRITERS = 0
HISTORICAL VALIDATORS = archives/phase/2026-08-15/ntt_closeout/experiment/scripts/
NTT CLOSEOUT BUNDLE = PASS
NEW ARCHIVE ROOT = archives/phase/2026-08-15/ntt_closeout/experiment/
H4 SOURCE HASH RELATION = IDENTICAL_HASH for checked main/kernel/data
CRITICAL HASH MATCH = YES
NEW BROKEN LIVE REFERENCES = 0
STALE CURRENT REFERENCES = 0
NEW MACHINE-ABSOLUTE REFERENCES = 0
ACTIVE SOURCE MODIFICATIONS = 0
FROZEN EVIDENCE MODIFICATIONS = 0
OBSERVER RTL MODIFICATIONS = 0
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
