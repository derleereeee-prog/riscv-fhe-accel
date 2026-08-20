# Goal 3J — gem5 Frozen Result Family Recheck & Archive Consolidation

## Result

`GEM5_FROZEN_CONSOLIDATION_PARTIAL`

All 17 Goal 3C gem5 families were rechecked using the authoritative Goal 3C maps and the
Goal 3H writer closure.  No simulation, benchmark replay, provenance re-investigation,
or physical migration was performed.  The important state transition is complete:
`CURRENT_DEVELOPMENT = 0` for the old output families.

## Recheck result

- Frozen provenance closed: 1 (G11).
- Frozen provenance partial: 12 (G01–G06, G08, G10, G12–G14, G17).
- Frozen orphan preserve: 2 (G07, G09).
- Rebuildable noncanonical: 2 (G15, G16), marked ready for a separate generated cleanup.
- Current development: 0.
- 17/17 families classified; unclassified = 0.

The three formerly current Makefile families (G12 Automorph, G13 Benchmark, G17 PMUL) and
root G03 are now frozen historical output because Goal 3H routed all new runs through
`tools/gem5/run_gem5.sh`.  Existing files were not deleted.

## m5out closure

Root `m5out/`, `pmul/m5out/`, `automorph/m5out/`, `benchmark/m5out/`, and the registered
example-app m5out families have zero current writers and zero current readers.  Their
ownership is explicit as frozen historical output or rebuildable noncanonical output;
unknown m5out ownership = 0.  The directories remain in place.

## Migration decision

No family met the complete migration gate with a verified existing archive taxonomy.  G01,
G02, G08, G09, G10, G11, and G14 remain `DEFER_NO_TAXONOMY`; other families remain
deferred for provenance/cleanup or because their existing target is not authorized.  No
new date range or archive root was invented.  `gem5-results/`, `m5out/`, and the relevant
`results/` subtrees were not moved and no empty root was removed.

## Integrity and references

- 124 family files were hashed in the pre-move manifest; all source hashes verify.
- Archive-side hashes are `NOT_COPIED` because migration was deferred.
- Historical old-path occurrences are classified as historical literals, provenance, or
  migration metadata.  Current live old-path references = 0; unknown references = 0.
- New machine-absolute live references = 0.
- Provenance-partial evidence deletions = 0; orphan evidence deletions = 0.
- gem5 source, benchmark source, OpenFHE, Ara RTL, and observer RTL modifications = 0.

## Evidence

- `GOAL_3J_GEM5_FAMILY_RECHECK.tsv`
- `GOAL_3J_M5OUT_CLOSURE.tsv`
- `GOAL_3J_ARCHIVE_ELIGIBILITY.tsv`
- `GOAL_3J_PREMOVE_MANIFEST.tsv`
- `GOAL_3J_FAMILY_INTEGRITY.tsv`
- `GOAL_3J_REFERENCE_REWRITE_MAP.tsv`
- `GOAL_3J_EXECUTION_LOG.tsv`

```text
GOAL 3J RESULT = GEM5_FROZEN_CONSOLIDATION_PARTIAL
TOTAL FAMILIES = 17
FROZEN PROVENANCE CLOSED = 1
FROZEN PROVENANCE PARTIAL = 12
FROZEN ORPHAN PRESERVE = 2
REBUILDABLE NONCANONICAL = 2
CURRENT DEVELOPMENT = 0
ROOT M5OUT CURRENT WRITERS = 0
NESTED M5OUT CURRENT WRITERS = 0
UNKNOWN M5OUT OWNERSHIP = 0
FAMILIES MIGRATED = 0
FAMILIES DEFERRED NO TAXONOMY = 7
FILES MOVED = 0
BYTES MOVED = 0
GEM5-RESULTS ROOT STATUS = RETAINED_FROZEN_MIXED
M5OUT ROOT STATUS = RETAINED_FROZEN_HISTORICAL
RESULTS GEM5 PORTION STATUS = RETAINED_FROZEN_OR_REBUILDABLE
READY FOR GENERATED CLEANUP = G15 G16
NEW BROKEN LIVE REFERENCES = 0
STALE CURRENT REFERENCES = 0
UNKNOWN REFERENCES = 0
SIMULATION = 0
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
