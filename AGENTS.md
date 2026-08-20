# AGENTS.md — NTT-RVV Project Operating Rules

## Repository navigation

Before modifying this repository:

1. Read `PROJECT_HANDOFF.md`.
2. Use `worklog/FINAL_CANONICAL_ENTRY_MAP.tsv` as the authoritative
   mapping for current source, runner, analyzer, output root, and
   historical evidence.
3. Use `worklog/FINAL_ROOT_STATE.tsv` for root ownership and
   preserve-in-place policy.

Do not rediscover current ownership from historical directories when
the canonical maps already answer it.

## Source ownership

- Current Ara/FHE research applications live under
  `external_repos/ara/apps/fhe_*`.
- The standalone subsystem lives under `standalone/`.
- Canonical analysis tooling lives under `analysis/`.
- `archives/` contains frozen historical evidence and is read-only
  unless a task explicitly authorizes archival modification.

Do not treat similarly named historical source trees as current source.

## Output policy

New generated experiment output must go under:

- `runs/development/<capability>/<run-id>/`, or
- `runs/validation/<capability>/<run-id>/`.

Do not leave ELF, logs, traces, CSVs, dumps, simulation outputs,
or temporary experiment directories in the repository root or beside
canonical source files.

## Documentation and planning

New task books, research plans, handoff notes, experiment interpretation,
and project metadata belong under `worklog/`.

Do not create new loose planning files in the repository root.

## Root policy

Do not create new root-level files or directories unless they are
repository-wide entry points or configuration and the task explicitly
requires them.

Existing preserve-in-place roots are intentional. Do not reorganize
them merely because they look historical.

## Historical evidence

Do not modify or develop directly inside `archives/`.

Historical reports, migration metadata, and old path literals should
not be rewritten merely to match the current layout.

## Task execution

Before changing code:

1. Identify the capability in `FINAL_CANONICAL_ENTRY_MAP.tsv`.
2. State the exact current source and tooling that will be touched.
3. Keep changes within that ownership boundary unless dependencies
   require otherwise.
4. Run the capability's declared validation after modification.

If something remains unresolved, report the exact missing evidence or
technical blocker. Do not use `unresolved` as a substitute for investigation.