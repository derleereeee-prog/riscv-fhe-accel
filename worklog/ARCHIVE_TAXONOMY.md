# Archive taxonomy policy

## Meaning of `archives/phase/<phase>`

`phase` denotes a verified experiment/evidence window or a documented closeout window. It is not the date on which a file was migrated. Existing roots are historical and mixed: the July ranges are experiment windows, while `2026-08-15` is an NTT closeout window. This legacy mixture is documented, not rewritten.

## Placement rules

- **T1** — A directly evidenced single date may use `archives/phase/YYYY-MM-DD/<capability>/`. A timestamp and provenance note are required; a single-day phase is legal.
- **T2** — Directly evidenced endpoints may use `archives/phase/YYYY-MM-DD_to_YYYY-MM-DD/<capability>/`. A new phase root may be proposed, but is not created by a taxonomy-only goal.
- **T3** — A cross-phase bundle is split only when each item has reliable phase binding. Otherwise the complete bundle remains in place with a cross-phase manifest.
- **T4** — Partial provenance may be archived when its boundary is closed and readers/writers are zero, provided missing provenance is recorded explicitly. Archive placement never claims complete provenance.
- **T5** — An orphan may be archived when its boundary and integrity are known; incomplete binding remains explicit. If its date/boundary is not known, it stays in place.
- **T6** — A migration timestamp is never substituted for an experiment date. Unknown or conflicting dates use an explicit preserve-in-place fallback.

No `archives/historical`, `archives/misc`, `archives/old`, or `archives/uncategorized` roots are permitted under this policy. Goal 3L changes no physical files and does not modify existing archive contents.

## Deferred bundles

`hardware_baseline/` spans 2026-07-07 through 2026-07-17 and contains orchestration, scripts, logs, and evidence whose safe split is not proven. Its policy placement is `PRESERVE_IN_PLACE_CROSS_PHASE`, not an unresolved taxonomy blocker. Gem5 G01–G17 have explicit destinations or preserve-in-place fallbacks in the placement maps; G15/G16 were already removed as rebuildable outputs by Goal 3K.
