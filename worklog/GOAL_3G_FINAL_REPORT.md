# Goal 3G — Detached Worktree Provenance & Deletion Readiness Audit

## Result

`WORKTREE_DELETION_READINESS_PARTIAL`

本轮只读审计完成，删除量为 0。`.worktrees/` 不是普通目录：它由 `external_repos/ara` 注册，根仓库自己的 `git worktree list` 不显示它。该 worktree 的 source identity 尚未完全闭合，不能删除。

## Inventory

唯一目录：`.worktrees/ara-roofline-v2-baseline`

- size: `24,971,186,408` bytes（24.971 GB decimal）
- files: `19,430`
- registration: `external_repos/ara` registered linked worktree
- HEAD: `ab4158aeeb552a5b6f9aebed7fca0e51aa003534`
- branch state: detached, same commit as `external_repos/ara` `main` and `origin/main`
- root repository `git worktree list`: does not enumerate it because it belongs to the nested Ara repository

## Dirty and unique state

`git -C .worktrees/ara-roofline-v2-baseline status --short --untracked-files=all` found:

- modified tracked: 2 (`hardware/Makefile`, `hardware/tb/ara_tb_verilator.sv`)
- deleted tracked: 0
- staged: 0
- untracked total: 12,299
- untracked source-like files: 5,957 (`.c/.h/.S/.sv/.py/.sh/.md`, Makefiles, patches, etc.)
- other untracked/generated: 6,342

因此它满足 `PRESERVE_UNTRACKED_UNIQUE_FILES`，同时也具有 dirty tracked state。不能按“主要是 build output”推断可删除。

## Source relation

ModDown A2 和 MAC M1 的关键 kernel/main/data 文件分别与 canonical app 和 frozen archive `IDENTICAL_HASH`，并已由 Goal 3F R04/R05 exact replay 接管。但 worktree 仍包含没有 replacement 的 Roofline V2 Barrett verified source（例如 `kernel/barrett.c`、`main.c`），以及大量未分类 source/RTL/scripts。故整棵 worktree 不能以局部 hash closure 删除。

Current executable workflows 没有读取或写入该 worktree；现有命中主要是历史 recipe、provenance 和 migration metadata，均标为 `HISTORICAL_LITERAL` 或 `MIGRATION_METADATA`。这些历史路径不能作为删除 dirty/unique source 的理由。

## Reclaim decision

```text
TOTAL WORKTREES = 1
REGISTERED WORKTREES = 1 (under external_repos/ara)
UNREGISTERED WORKTREE DIRS = 0
SAFE TO REMOVE = 0
PRESERVE = 1
TOTAL WORKTREE SIZE = 24,971,186,408 bytes
SAFE RECLAIMABLE SIZE = 0
BLOCKED SIZE = 24,971,186,408 bytes
DIRTY WORKTREES = 1
UNIQUE UNTRACKED WORKTREES = 1
UNIQUE COMMIT WORKTREES = 0
CURRENT-DEPENDENCY WORKTREES = 0
BARRETT WORKTREES = 1 (unclosed Roofline source remains)
NTT WORKTREES = 1 (no unique NTT closure established)
MODDOWN WORKTREES = 1 (key files replaced, whole tree dirty)
MAC WORKTREES = 1 (key files replaced, whole tree dirty)
POLYMAC WORKTREES = 1 (no whole-tree closure established)
UNCLASSIFIED = 0
WORKTREE DELETIONS = 0
BRANCH DELETIONS = 0
ACTIVE SOURCE MODIFICATIONS = 0
ARCHIVE MODIFICATIONS = 0
SAFE TO BEGIN WORKTREE REMOVAL = NO
NEXT STEP = STOP AND RETURN RESULTS FOR REVIEW
```

Detailed evidence is in `GOAL_3G_WORKTREE_INVENTORY.tsv`, `GOAL_3G_WORKTREE_GIT_STATE.tsv`, `GOAL_3G_WORKTREE_SOURCE_RELATION.tsv`, `GOAL_3G_WORKTREE_DEPENDENCY_MAP.tsv`, `GOAL_3G_WORKTREE_DELETION_READINESS.tsv`, and `GOAL_3G_WORKTREE_SIZE_MAP.tsv`.
