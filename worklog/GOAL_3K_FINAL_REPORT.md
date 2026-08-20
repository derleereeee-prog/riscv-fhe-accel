# Goal 3K — gem5 Proven Rebuildable Output Cleanup

## Result

`GEM5_REBUILDABLE_CLEANUP_PASS`

Only G15 and G16 were processed.  Both are generated CMake build outputs with known
producers, known inputs/configuration, resolvable rebuild recipes, zero current readers,
and zero current writers.  No frozen or provenance-bearing family was touched.

## Rebuild gate

- G15: `example-ofhe-app/build/m5out/` — PASS.
- G16: `example-ofhe-app/build-scalar/m5out/` — PASS.
- Producer: the corresponding CMake build tree.
- Recipe resolution: `make -C example-ofhe-app/build[-scalar] -n neural-net-small` — PASS.
- Inputs/config: CMake source, cache, and existing executable present — PASS.
- Canonical future output: `runs/development/gem5/<run-id>/` — PASS.
- No simulation or rebuild was executed.

## Deletion

Exactly the eight files listed in the deletion manifest were removed:

- G15: 4 files, 127,358 bytes.
- G16: 4 files, 127,386 bytes.
- Total: 8 files, 254,744 logical bytes.

Only the now-empty `example-ofhe-app/build/m5out/` and
`example-ofhe-app/build-scalar/m5out/` directories were removed.  Their build parents
remain.  No `rm -rf` was used.

## Remaining roots

- `gem5-results/`: 2 files, 95,527 bytes, G01 frozen partial.
- root `m5out/`: 7 files, 485,781 bytes, G03 frozen partial.
- `results/`: 81 files, 6,183,692 bytes, G04–G10 frozen/orphan families.
- G12, G13, and G17 nested m5out remain untouched.

## Safety and references

- Protected G01–G14 and G17 integrity scan: PASS.
- Frozen evidence deletions: 0.
- Provenance-partial deletions: 0.
- Orphan deletions: 0.
- Current live references to G15/G16 old paths: 0.
- Unknown post-delete references: 0.
- Remaining historical manifest and Goal metadata references are classified as metadata;
  historical literals were not rewritten.
- gem5 source, benchmark source, Ara RTL, OpenFHE, and observer RTL modifications: 0.

```text
GOAL 3K RESULT = GEM5_REBUILDABLE_CLEANUP_PASS
G15 = PASS
G16 = PASS
FAMILIES DELETED = G15 G16
FILES DELETED = 8
BYTES RECLAIMED = 254744
GEM5-RESULTS REMAINING FAMILIES = G01
M5OUT REMAINING FAMILIES = G03 G12 G13 G17
RESULTS REMAINING FAMILIES = G04 G05 G06 G07 G08 G09 G10
EMPTY ROOTS REMOVED = 2 nested family directories
FROZEN EVIDENCE DELETIONS = 0
PROVENANCE-PARTIAL DELETIONS = 0
ORPHAN DELETIONS = 0
NEW BROKEN LIVE REFERENCES = 0
UNKNOWN REFERENCES = 0
SIMULATION SWEEP = 0
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
