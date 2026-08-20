# Ara local research overlay

Base repository:

- https://github.com/pulp-platform/ara.git
- base commit: ab4158aeeb552a5b6f9aebed7fca0e51aa003534

This directory preserves project-local Ara work that is not available from
the upstream repository.

Contents:

- `ara_tracked_changes_2026-08-20.patch`
  - modifications to files already tracked by upstream Ara.
- `ara_fhe_sources_2026-08-20.tar.gz`
  - project FHE application sources, project lane configurations, and
    project observer RTL.
- `ara_worktree_status_2026-08-20.txt`
  - identity record of the source working tree at capture time.

The top-level project records `external_repos/ara` as an upstream Ara
submodule. Generated build directories, ELF files, waveforms, and other
rebuildable outputs are intentionally excluded from the source snapshot.
