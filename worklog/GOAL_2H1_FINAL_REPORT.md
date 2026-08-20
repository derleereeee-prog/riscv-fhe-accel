# Goal 2H.1 — Barrett Analyzer Decoupling & Bundle Migration

## Result

`BARRETT_BUNDLE_MIGRATION_PASS`

The canonical Candidate S analyzer now requires an explicit `--runs-root <path>`, has no fallback to the former research path, and fails closed for a missing directory. Its calculation logic was not changed. The approved Barrett evidence components were migrated to the archive experiment root after both old-root and archive-root semantic validation passed.

## Validation

- Old-root frozen-trace analysis: PASS (`83457` baseline, `68610` Candidate S, delta `14847`, reduction `17.79%`).
- Archive-root analysis: PASS with byte-identical generated CSV outputs.
- No-argument invocation exits with usage/error status; no path is guessed.
- Critical report, ELF, trace, and result-table hashes: MATCH.
- New broken live references: 0.
- Stale current old-root references: 0.
- New machine-absolute live references: 0.
- Historical literals and Goal 2G records were not rewritten.
- `UNPROVEN_CURRENT_EQUIVALENCE` remains explicit.
- Old root retains only the Goal 2G-excluded `__pycache__` file; no broad root deletion was performed.

## Decision block

```text
GOAL 2H.1 RESULT = BARRETT_BUNDLE_MIGRATION_PASS
CANONICAL ANALYZER = analysis/barrett/candidate_s/analyze_v13.py --runs-root <path>
HARDCODED OLD RESEARCH PATHS = 0
OLD-ROOT ANALYZER VALIDATION = PASS
ARCHIVE-ROOT ANALYZER VALIDATION = PASS
BARRETT BUNDLE = PASS
OLD ROOT STATUS = retained only excluded __pycache__
NEW ARCHIVE ROOT = archives/phase/2026-07-27_to_08-10/barrett_candidate_s/experiment/
CRITICAL HASH MATCH = YES
NEW BROKEN LIVE REFERENCES = 0
STALE CURRENT REFERENCES = 0
NEW MACHINE-ABSOLUTE REFERENCES = 0
HISTORICAL ANALYZER MODIFICATIONS = 0
FROZEN EVIDENCE MODIFICATIONS = 0
BARRETT ACTIVE SOURCE MODIFICATIONS = 0
OBSERVER RTL MODIFICATIONS = 0
CURRENT SOURCE ↔ CANDIDATE S = UNPROVEN_CURRENT_EQUIVALENCE
GOAL 2H OVERALL = 5 / 5 AUTHORIZED BUNDLES MIGRATED
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
