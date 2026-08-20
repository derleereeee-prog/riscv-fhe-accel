# Goal 3L — Archive Taxonomy Closure

## Result

`ARCHIVE_TAXONOMY_CLOSED`

The meaning of phase roots, the legacy mixed taxonomy, and rules T1–T6 are explicit in `ARCHIVE_TAXONOMY.md` and the rule map. Single-day roots are legal when directly evidenced. Cross-phase bundles use a documented preserve-in-place fallback; partial provenance and orphan status are not silently upgraded.

## Placement decisions

- `hardware_baseline/`: 217 files, direct evidence spanning 2026-07-07..2026-07-17; `PRESERVE_IN_PLACE_CROSS_PHASE`, migration not authorized in this goal.
- G01–G17: every family has an explicit proposed archive target or `NONE_PRESERVE_IN_PLACE` fallback. G11, G08, G09, and G10 have date-bound proposed targets; G01 retains its May20-vs-May21 date conflict in metadata; G02 has a directly bounded May30–31 proposal. G15/G16 are already `REMOVED_REBUILDABLE`.

## Integrity and scope

Files moved: 0. Files deleted: 0. Existing archive modifications: 0. Simulation/rebuild: 0. Current readers and writers for audited bundles: 0. Taxonomy blockers after policy: 0. Provenance/date blockers remain explicitly listed in `GOAL_3L_BLOCKER_MAP.tsv` and do not imply data loss.

## Outputs

`ARCHIVE_TAXONOMY.md`, `ARCHIVE_PLACEMENT_MAP.tsv`, `GOAL_3L_EXISTING_TAXONOMY_MAP.tsv`, `GOAL_3L_TAXONOMY_RULE_MAP.tsv`, `GOAL_3L_HWBASE_PLACEMENT.tsv`, `GOAL_3L_GEM5_PLACEMENT.tsv`, and `GOAL_3L_BLOCKER_MAP.tsv`.

`GOAL 3L RESULT = ARCHIVE_TAXONOMY_CLOSED`
