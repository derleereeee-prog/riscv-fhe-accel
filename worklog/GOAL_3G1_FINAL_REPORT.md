# Goal 3G.1 — Ara Roofline Worktree Unique-State Preservation

## Result

`WORKTREE_UNIQUE_STATE_PRESERVATION_PASS`

This goal audited and extracted the state required to make a later deletion decision for
`.worktrees/ara-roofline-v2-baseline`.  It did **not** delete, detach, reset, clean, or
remove the worktree.

## Composition audited

- Git worktree: `/home/derleere/NTT-RVV-project/.worktrees/ara-roofline-v2-baseline`.
- 12,299 untracked paths were enumerated.  The source-like manifest contains 6,014 files;
  every row is classified: 19 unique historical sources (57,638 bytes),
  950 duplicate/non-unique sources (1,154,680,659 bytes), and 5,045 generated/rebuildable
  source-like files (13,530,214,052 bytes).  The remaining 6,285 untracked paths are
  classified as non-source evidence/build output in the composition map.
  Goal 3G's earlier snapshot quoted 5,957 source-like files; this execution-time
  re-enumeration found 6,014 and closed all of the currently present rows rather than
  silently omitting the 57-path delta.
- Two tracked files are dirty: `hardware/Makefile` and
  `hardware/tb/ara_tb_verilator.sv`.  No tracked deletion or staged change was found.
- The worktree has no unique commit: its detached `HEAD` is reachable from the Ara main
  line.  Current executable readers/writers to this worktree remain zero.
- A further 6,134 ignored build paths (1,695,108,700 bytes) are accounted for separately
  in the composition map; they were not mixed into the 12,299 Git-untracked-path count.

## Preservation performed

The 19 unique source-like files were copied byte-for-byte under:

`archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/source_snapshots/ara-roofline-v2-baseline/unique/`

The complete source/input portions of the unique Roofline app families were retained as
supporting snapshot material.  The two dirty tracked files were copied under `tracked/`;
their exact binary patch is at
`worklog/goal3g1/ara-roofline-v2-baseline_tracked.patch` with its diffstat beside it.
All 43 preservation rows have SHA-256 equality between source and snapshot.  No current
Ara source, observer RTL, active run, or existing archive evidence was rewritten.

## Readiness decision

`GOAL_3G1_DELETION_READINESS.tsv` records `deletion_ready=YES` after preservation:
unresolved source-like state is zero, unique state is archived, the dirty tracked state is
recoverable, no unique commit exists, and no current reader/writer points at the worktree.
This is a readiness result only.  Physical removal is explicitly deferred to a separate
authorized goal.

Capability closure is recorded as `CLOSED` for NTT, ModDown, MAC, Poly-MAC/FastKS,
Barrett/Roofline, and observer RTL.  NTT/ModDown/MAC source matches or existing canonical
archives; the Roofline variants and observer dirty state are preserved in this snapshot;
Poly-MAC/FastKS has current canonical source and its worktree variants are either matched
or preserved.  These are provenance/ownership conclusions, not replay claims.

## Evidence files

- `GOAL_3G1_TRACKED_DIFF_MAP.tsv`
- `GOAL_3G1_UNTRACKED_FAMILY_MAP.tsv`
- `GOAL_3G1_UNIQUE_SOURCE_MAP.tsv`
- `GOAL_3G1_PRESERVATION_MAP.tsv`
- `GOAL_3G1_WORKTREE_COMPOSITION.tsv`
- `GOAL_3G1_DELETION_READINESS.tsv`
- `GOAL_3G1_EXECUTION_LOG.tsv`
- `goal3g1/ara-roofline-v2-baseline_tracked.patch`

## Safety

No `.worktrees` object was removed.  No benchmark replay or algorithm modification was
performed.  Historical paths remain historical metadata; the snapshot is not promoted to
the active Ara source layer.

## Final decision

```text
GOAL 3G.1 RESULT = WORKTREE_UNIQUE_STATE_PRESERVATION_PASS
WORKTREE SIZE (execution-time filesystem scan) = 25,186,275,728 bytes
TRACKED MODIFIED FILES = 2
TRACKED MODIFICATIONS PRESERVED = YES
UNTRACKED TOTAL = 12,299 (plus 6,134 ignored build paths)
UNTRACKED SOURCE-LIKE CLASSIFIED = 6,014 / 6,014
UNIQUE PROJECT FILES = 19
UNIQUE PROJECT BYTES = 57,638
GENERATED/REBUILDABLE FILES = 5,045
GENERATED/REBUILDABLE BYTES = 13,530,214,052
DUPLICATE/NON-UNIQUE FILES = 950
DUPLICATE/NON-UNIQUE BYTES = 1,154,680,659
UNRESOLVED UNIQUE SOURCE-LIKE STATE = 0
PRESERVED UNIQUE SOURCE FILES = 19
PRESERVED DIRTY TRACKED FILES = 2
HASH MISMATCHES = 0
CURRENT READERS/WRITERS = 0
UNIQUE COMMITS = 0
NTT = CLOSED
MODDOWN = CLOSED
MAC = CLOSED
POLYMAC = CLOSED
BARRETT/ROOFLINE = CLOSED
OBSERVER RTL = CLOSED
WORKTREE DELETED = NO
NEXT STEP = STOP; any physical removal requires a new authorized goal
```
