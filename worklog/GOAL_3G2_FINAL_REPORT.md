# Goal 3G.2 — Ara Historical Worktree Removal

## Result

`WORKTREE_REMOVAL_PASS`

The linked worktree was removed through the owning repository with:

```text
git -C external_repos/ara worktree remove --force /home/derleere/NTT-RVV-project/.worktrees/ara-roofline-v2-baseline
```

No `rm -rf`, `git clean`, `git reset`, checkout, branch deletion, tag deletion, or manual
Git metadata deletion was used.

## Pre-removal gate

- Worktree registered under `external_repos/ara`: yes.
- HEAD: `ab4158aeeb552a5b6f9aebed7fca0e51aa003534`, reachable from Ara main.
- Lock: `UNLOCKED`.
- Current readers/writers: 0/0; unique commit: no.
- Goal 3G.1 preservation recheck: 43/43 rows hash matched (19 unique source files and 2
  dirty tracked snapshots included).

## Removal and post-checks

- Git removal command: exit 0.
- Old filesystem path: absent.
- Ara worktree registration: absent.
- Empty `.worktrees/` parent: removed only after confirming it was empty.
- Ara HEAD and pre-existing dirty status are unchanged; canonical source hashes for Barrett,
  NTT N=4096, ModDown A2, MAC M1, and FastKS direct are unchanged.
- Post-removal archive preservation check: 43/43 PASS.

## Space

The removed worktree occupied 24,971,186,408 logical bytes.  Project logical size fell
from 54,686,037,922 to 29,714,750,468 bytes (24,971,287,454-byte delta).  Filesystem
available space increased by 25,027,985,408 bytes.  These are reported separately because
logical and allocated space differ.

## References

The old path scan found 53 remaining occurrences.  All are classified as historical
literals, migration metadata, or preservation provenance; current live references = 0 and
unknown references = 0.  Historical Goal 3/3.1 records were not rewritten.

## Required evidence

- `goal3g2/pre_remove_worktree_list.txt`
- `goal3g2/pre_remove_status.txt`
- `goal3g2/pre_remove_diffstat.txt`
- `GOAL_3G2_PRE_REMOVE_CHECK.tsv`
- `GOAL_3G2_REMOVAL_LOG.tsv`
- `GOAL_3G2_POST_REMOVE_GIT_STATE.tsv`
- `GOAL_3G2_PRESERVATION_RECHECK.tsv`
- `GOAL_3G2_REFERENCE_AUDIT.tsv`
- `GOAL_3G2_SPACE_RECLAIM.tsv`

```text
GOAL 3G.2 RESULT = WORKTREE_REMOVAL_PASS
WORKTREE REMOVED = YES
OWNER REPOSITORY = external_repos/ara
OLD PATH EXISTS = NO
OLD REGISTRATION EXISTS = NO
STALE GIT METADATA = NO
EMPTY .worktrees ROOT REMOVED = YES
LOGICAL BYTES REMOVED = 24971186408
FILESYSTEM SPACE RECLAIMED = 25027985408
PRESERVED UNIQUE FILES = 19
PRESERVED DIRTY TRACKED FILES = 2
POST-REMOVE PRESERVATION HASH CHECK = PASS (43/43)
CURRENT LIVE OLD-PATH REFERENCES = 0
UNKNOWN OLD-PATH REFERENCES = 0
ARA ACTIVE SOURCE MODIFICATIONS = 0
ARCHIVE EXISTING EVIDENCE MODIFICATIONS = 0
BRANCH/TAG DELETIONS = 0/0
GIT RESET/CLEAN = 0/0
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```
