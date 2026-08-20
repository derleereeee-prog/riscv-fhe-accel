# Goal 3Q — OpenFHE Install Prefix Relocation

## Result

`OPENFHE_PREFIX_RELOCATION_FAILED_ROLLED_BACK`

No prefix was moved, copied, rewritten, or deleted. The rollback decision was made at preflight, before any physical mutation.

Every candidate install exports an absolute old prefix in both package metadata classes:

- `lib/OpenFHE/OpenFHETargets.cmake` sets `_IMPORT_PREFIX` to its old `/home/derleere/NTT-RVV-project/openfhe-install*` path.
- `lib/OpenFHE/OpenFHEConfig.cmake` sets `OpenFHE_INCLUDE` and `OpenFHE_LIBDIR` to that same old absolute path.

Goal 3Q explicitly prohibits manually rewriting installed CMake exports. Moving any prefix would therefore leave invalid package metadata; all four were retained in place as `RELOCATION_FAILED_NONRELOCATABLE`.

## Preserved state

| Variant | Current physical prefix | Preflight package check | Relocation result |
|---|---|---|---|
| current | `openfhe-install/` | PASS | retained in place |
| baseline | `openfhe-install-baseline/` | PASS | retained in place |
| clang18 | `openfhe-install-clang18/` | PASS | retained in place |
| purescalar | `openfhe-install-purescalar/` | PASS | retained in place |

All 1,439 prefix files were included in the pre-move manifest. No prefix content changed. `openfhe-development/` and its four build trees remained at their original locations and were not modified. `openfhe-env/` was not created.

## Non-destructive checks

- Existing package-prefix checks: 4/4 PASS before the refused move.
- `standalone/benchmark/run_active.sh --check`: PASS.
- `make -C standalone/benchmark -n all`: PASS.
- gem5 path check: PASS; no simulation.

There are nine current live references to the old prefixes, deliberately retained because the prefixes did not move. The 162 other old-prefix matches are historical literals or migration metadata. Unknown references: 0.

```text
GOAL 3Q RESULT = OPENFHE_PREFIX_RELOCATION_FAILED_ROLLED_BACK
PREFIXES ROLLED BACK = current baseline clang18 purescalar
OLD PREFIX ROOTS REMOVED = 0
FILES MOVED = 0
BYTES MOVED = 0
PREFIX CONTENT LOSS = 0
OPENFHE SOURCE MODIFICATIONS = 0
BUILD TREE MODIFICATIONS = 0
REBUILD/REINSTALL = 0
```

The only safe future route is a dedicated OpenFHE rebuild/reinstall into relocatable prefixes or package exports generated for the new paths; it is outside Goal 3Q authority.
