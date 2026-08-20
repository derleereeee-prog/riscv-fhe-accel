# Project Handoff — Current Workflow and Evidence Boundaries

Read [PROJECT_INDEX.md](PROJECT_INDEX.md) first for canonical source truth. This document explains how to work in the reorganized repository without reviving historical trees.

## Workspace layout

| Location | Responsibility |
|---|---|
| `external_repos/ara/` | Canonical Ara checkout. |
| `external_repos/ara/apps/fhe_*/` | Writable current Ara/FHE research kernels. |
| `standalone/` | Separate standalone kernel subsystem and benchmark harness. |
| `analysis/` | Canonical current analyzers. |
| `runs/` | Current run outputs only. |
| `archives/` | Frozen historical evidence; do not modify while doing current development. |
| `tools/` | Shared tooling and workflow entry points. |
| `worklog/` | Plans, capability maps, migration metadata, and audit records. |
| `openfhe-development/` | Canonical OpenFHE source checkout. |
| `openfhe-install*` | Four intentionally retained, non-relocatable install prefixes. |
| `gem5-model/` | Canonical gem5 model source. |

## Current source and runners

| Capability | Writable source | Current runner |
|---|---|---|
| Barrett | `external_repos/ara/apps/fhe_barrett/` | Use its current app workflow; analyze with `analysis/barrett/`. |
| NTT1024 | `external_repos/ara/apps/fhe_ntt_openfhe_n1024/` | Historical I4 is evidence only; do not claim the current source is I4. |
| NTT4096 | `external_repos/ara/apps/fhe_ntt_openfhe_n4096/` | `run_active.sh --check|--build|--run` |
| ModDown A2 | `external_repos/ara/apps/fhe_moddown_full_branchless_a2/` | `run_active.sh` |
| MAC M1 | `external_repos/ara/apps/fhe_modular_mac_full_branchless_m1/` | `run_active.sh` |
| FastKS | `external_repos/ara/apps/fhe_fastks_direct/` | `run_active.sh --check|--build|--run` |

## Standalone subsystem

The legacy standalone subsystem is distinct from `external_repos/ara/apps/fhe_*` and lives only here:

```text
standalone/kernels/ntt/
standalone/kernels/pmul/
standalone/kernels/automorph/
standalone/kernels/decomp/
standalone/benchmark/
```

Run `standalone/benchmark/run_active.sh --check` before using its build workflow. Current benchmark output remains under `runs/development/benchmark/`.

## Canonical analysis entry points

| Analysis | Canonical location |
|---|---|
| Barrett RAW | `analysis/barrett/raw_dependency/` |
| Barrett cadence | `analysis/barrett/cadence/` |
| Barrett VLSU/WB | `analysis/barrett/vlsu_wb/` |
| Barrett operand gating | `analysis/barrett/operand_gating/` |
| Barrett Candidate S | `analysis/barrett/candidate_s/` |
| NTT dependency | `analysis/ntt/dependency/` |
| NTT hardware closure | `analysis/ntt/hw_closure/` |
| Roofline | `analysis/roofline/` |

Start new experiments with these `analysis/` tools. Do not reactivate an archived/research V-number merely because its name appears related.

## Intentional preserve-in-place state

The following are explained retained state, not cleanup candidates:

```text
hardware_baseline/
gem5-results/
m5out/
results/
standalone/kernels/automorph/m5out/   # G12
standalone/benchmark/m5out/           # G13
standalone/kernels/pmul/m5out/         # G17
trace_hart_0.dasm                      # PRESERVE_IN_PLACE_UNBOUND_TRACE
```

`trace_hart_0.dasm` has no exact producer/ELF/run binding. Preserve it; do not expand forensic work solely to relocate it.

The four `openfhe-install*` prefixes are intentionally retained. Goal 3Q proved their installed CMake metadata contains absolute original-prefix paths; relocating them without rebuild/reinstall is unsafe. Do not move them directly.

## Operational rules

- Modify writable source, not archived evidence.
- Use `tools/gem5/run_gem5.sh` for gem5 workflows; output belongs in `runs/development/gem5/<run-id>/`.
- Source `tools/openfhe/env.sh` for a selected OpenFHE variant and validate it with `tools/openfhe/check_prefix.sh`.
- For current canonical entries and reproduction boundaries, consult `worklog/FINAL_CANONICAL_ENTRY_MAP.tsv` and `worklog/FINAL_REPRODUCTION_STATUS.tsv`.
