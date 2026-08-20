# Goal 3M — Taxonomy-Authorized gem5 Historical Family Archive

## Result

`GEM5_TAXONOMY_ARCHIVE_PASS`

The authorized set was read mechanically from Goal 3L: **G02, G08, G09, G10, G11**. Each family passed source existence, zero-reader/zero-writer, target-collision, staged-copy, file-count, byte-count, and SHA-256 checks. Each archive target contains a `PROVENANCE_METADATA.tsv` that preserves partial/orphan status and distinguishes migration date from experiment date.

## Migration

- Evidence files moved: **63**
- Logical bytes moved: **4,529,889**
- Migrated: G02, G08, G09, G10, G11
- Rolled back: none
- Preserve in place: G01, G03, G04, G05, G06, G07, G12, G13, G14, G17
- Removed rebuildable (Goal 3K, not recreated): G15, G16
- Unauthorized moves: 0; hardware baseline unchanged.

## Root status

`gem5-results/` retained G01 (2 files, 95,527 bytes). Root `m5out/` retained G03 (7 files, 485,781 bytes). `results/` retained G04–G07 (28 files, 1,675,963 bytes). Nested `automorph/m5out`, `benchmark/m5out`, and `pmul/m5out` retain G12/G13/G17. No root was removed because preserved families remain.

## References and integrity

Current live old-path references: **0**. Unknown old-path references: **0**. Remaining matches are explicitly classified as migration metadata or historical literals; historical commands were not rewritten. Provenance status upgrades: 0. Orphan status upgrades: 0. Source/benchmark/RTL changes: 0. Simulation, benchmark replay, and rebuild: 0. Historical evidence loss: 0.

`ARCHIVE_PLACEMENT_MAP.tsv` and `PROJECT_INDEX.md` now reflect the migrated disposition. Detailed evidence is in the Goal 3M manifests, integrity map, reference map, root map, and execution log.

```text
GOAL 3M RESULT = GEM5_TAXONOMY_ARCHIVE_PASS
AUTHORIZED FAMILIES = G02 G08 G09 G10 G11
MIGRATED FAMILIES = G02 G08 G09 G10 G11
ROLLED-BACK FAMILIES = NONE
PRESERVE-IN-PLACE FAMILIES = G01 G03 G04 G05 G06 G07 G12 G13 G14 G17
REMOVED REBUILDABLE = G15 G16
FILES MOVED = 63
BYTES MOVED = 4529889
CURRENT LIVE OLD-PATH REFERENCES = 0
UNKNOWN OLD-PATH REFERENCES = 0
SIMULATION = 0
HARDWARE_BASELINE STATUS = PRESERVE_IN_PLACE_CROSS_PHASE
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
