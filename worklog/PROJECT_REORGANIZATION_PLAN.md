# Project Reorganization Plan (observation and design only)

## Hard restriction

> **DO NOT move, rename, delete, deduplicate, rebuild, regenerate, or modify any existing project asset during this goal. This is an observation-and-design-only phase.**

> Existing worklog documents are evidence inputs, not migration instructions. In particular, do not execute historical MOVE MATRIX entries mechanically.

Historical move matrices contain unsafe or stale examples, including paths such as `hardware_baseline/scripts/hardware_baseline/scripts/` and `results/results/`. They must be re-derived from the current maps, never replayed.

## Current-state scope

The authoritative filesystem is the current worktree `/home/derleere/NTT-RVV-project` plus the referenced external Ara worktree and OpenFHE checkout. The complete top-level and second-level inventory is [CURRENT_PROJECT_MAP.tsv](CURRENT_PROJECT_MAP.tsv). The named capability bindings are [CANONICAL_ASSET_MAP.tsv](CANONICAL_ASSET_MAP.tsv).

Observed time gaps relevant to reconstruction:

- **2026-06-18～07-06:** only four directly dated root assets were found (`paper/draft_main.tex`, three `ISA_reference/paper_*`, `HANDOFF_HW_EXTENSION.md`). No complete experiment batch is proven; classify the interval as `UNKNOWN_DO_NOT_TOUCH`, not empty.
- **2026-07-19～07-26:** substantial Barrett/OpenFHE work is present: `pmul/`, OpenFHE RVV headers/sources and build products dated 07-26. It is a bridge between Poly-MAC and Roofline, but no single authoritative phase report was found; retain as `UNKNOWN_DO_NOT_TOUCH` until a report-to-run closure is supplied.
- **2026-08-11～08-14:** current low-level source and observer activity is present in `automorph/`, `decomp/`, `pmul/`, root `data/`, `report/roofline_ara_fhe/`, and `external_repos/ara` build/testbench trees. NTT observer refactors and Barrett V13–V17 overlap this interval. It is not part of the 08-15 closeout and must remain separately classified.

## Goal completion conditions

This design goal is complete only when:

**A.** every top-level current project subtree is classified in `CURRENT_PROJECT_MAP.tsv`;

**B.** every known active research capability has exactly one canonical location, or an explicitly justified unresolved status with missing evidence and migration impact;

**C.** a target directory architecture is proposed;

**D.** every proposed move has dependency, required path updates, validation, and rollback information;

**E.** no physical migration has occurred.

`UNKNOWN_DO_NOT_TOUCH` is not a shortcut. Each such row states why it is unresolved, what evidence is missing, and whether it blocks migration.

## Proposed target architecture (not executed)

```text
project/
  src/
    ara/                 # external Ara checkout remains an external dependency
    openfhe/             # OpenFHE source checkout
    kernels/{barrett,ntt,moddown,mac,automorph,decomp}/
  hw/
    rtl/                 # Ara RTL, read-only external mirror/reference
    observers/{fu,vrf,vlsu,scoreboard,identity,lane}/
    configs/{ara,gem5}/
  experiments/
    active/{barrett,ntt,moddown,mac,automorph,fastks}/
    runs/<experiment>/<run-id>/
  analysis/{scripts,data,figures}/
  reports/{current,phase,meetings}/
  archives/{historical,failed,unknown}/
  generated/{obj,elf,dump,verilator,gem5,m5out}/
  worklog/{index,audits,design}/
```

The target architecture is a proposal only. External repositories, existing build trees and generated products are not copied or rebuilt in this goal.

## Classification policy

- `ACTIVE`: current source, canonical candidate, active observer or maintained execution/analysis entry point.
- `ARCHIVE`: historical reports, completed experiment snapshots and phase evidence that remain searchable.
- `GENERATED`: ELF, object files, Verilator output, `m5out`, logs, caches and other reproducible products; never deduplicate without a hash/provenance policy.
- `EXTERNAL`: upstream checkouts, toolchains, virtual environments and detached worktrees whose ownership/lifecycle is outside this map.
- `UNKNOWN_DO_NOT_TOUCH`: evidence or ownership is insufficient; do not move or alter it.

## Proposed move register

The following are design candidates only. Rows with `proposed_new_path = KEEP` are intentional canonical anchors and require no move.

|old_path|proposed_new_path|reason|dependencies|required_path_updates|validation|rollback|
|---|---|---|---|---|---|---|
|`research/ara_barrett_vminu_correction/`|`experiments/active/barrett/candidate_s/`|make Candidate S the unique active Barrett experiment|`external_repos/ara/apps/fhe_barrett*`, Ara simulator, reports|run scripts, report links, manifests, README links|hash ELF/dump; replay recorded command; verify all result paths|restore old directory and links from backup; no source overwrite|
|`research/ara_ntt_final_closeout/`|`experiments/active/ntt/n4096_closeout/`|single canonical NTT H4/BEST location|Ara NTT app source, H4 defines, tables, verifier|`run_all.sh`, verifier, report links, worklog links|`verify_closeout.py`; compare ELF SHA and stage CSV|restore original directory and relative links|
|`research/ara_ntt_cross_butterfly_ilp/`|`archives/phase/2026-08-15/ntt_ilp/`|completed N=1024 schedule search is evidence, not current source|P0 frozen S3 artifact, stage logs|RESULTS links and manifests|recompute no data; verify all logs and CSV paths|restore old path|
|`research/ara_ntt_dependency_closure/`|`archives/phase/2026-08-15/ntt_dependency/`|observation-only closure archive|observer RTL, K0/H4 ELF, identity CSV|FINAL_REPORT links and observer paths|identity validation and edge latency checks|restore old path|
|`research/ara_moddown_ae_branchless_v1/`|`archives/phase/2026-08-15/moddown/a1/`|A1 is superseded by A2 but remains required baseline evidence|A2 comparison logs and source snapshots|A2 README/RESULTS references|hash and compare all three A1 runs|restore old path|
|`research/ara_moddown_full_branchless_v2/`|`experiments/active/moddown/a2/`|A2 is canonical ModDown best|A1 source/ELF, Ara simulator, full driver|RESULTS links and scripts|three replay cycles, disassembly and checksums|restore old path|
|`research/ara_modular_mac_full_branchless_v1/`|`experiments/active/mac/m1/`|M1 is canonical MAC best|M0 baseline, source snapshot, Ara simulator|README/RESULTS and worklog links|three replay cycles, static closure, SHA256SUMS|restore old path|
|`report/roofline_ara_fhe/`|`reports/phase/roofline_barrett/`|group related reports without changing evidence paths|all report/log/data relative links|every markdown link and script input|link checker + manifest/hash comparison|restore old path and links|
|`worklog/rebuild/*`|`worklog/audits/*`|separate audit design from historical phase evidence|all existing relative links|worklog README and cross-links|link checker; no duplicate source assets|restore old paths|
|`pmul/`, `automorph/`, `ntt/`, `decomp/`|`src/kernels/*`|consolidate standalone kernel sources|Makefiles, includes, benchmark scripts, OpenFHE overrides|Makefiles, includes, benchmark docs, build commands|clean-room path resolution without rebuilding in this goal|restore directories; keep object products in place|
|`benchmark/`, `gem5-model/`, `scripts/`, `tools/`|`analysis/scripts/` or `experiments/` by ownership|separate runners from kernel sources|all shell/Python imports and output paths|command docs and report links|static import/path audit; no execution required|restore old paths|
|`results/`, `gem5-results/`, `m5out/`, `logs/`, `*/bin`, Verilator build trees|`generated/*`|centralize generated products only after provenance is indexed|source ELF, config, run metadata, report references|all report/log/data links|hash manifest and consumer search|restore exact original paths; never regenerate as rollback|
|`hardware_baseline/`|`archives/phase/2026-07-07_to_2026-07-12/hardware_baseline/`|retain Ara2 baseline as phase evidence|reports, scripts, logs, external Ara apps|all report/script links; reject historical duplicated target paths|manifest/hash and link/path audit|restore original directory and links|
|`ISA_reference/`, `paper/`, `research_prompts/`, `example-ofhe-app/`|`archives/reference/`, `archives/paper/`, `archives/prompts/`, `archives/examples/`|separate non-runtime reference/evidence|documents, figures, example build outputs|document links and citations|path/link audit; no build regeneration|restore original paths|
|`openfhe-install*`|`generated/openfhe-install/<variant>/`|identify installation products apart from source checkout|consumer binaries, include/lib paths, variant labels|compile/link commands and environment docs|consumer resolution and prefix manifest|restore original prefixes|
|`.contam_bak/`|`archives/historical/contam_bak/`|keep backup outside active map|backup ownership and restore procedure|none until ownership verified|inventory and backup hash comparison|restore original backup path|
|`my_review/`|`archives/review/`|separate review notes from executable work|review files and owner metadata|links from current plans only after owner confirmation|owner/path inventory|restore original path|
|root planning/docs (`TODOlist.md`, `schedule.md`, patches, handoffs)|`archives/root-docs/` or `KEEP` per row|avoid moving possibly active instructions blindly|owner/date/version and references|all direct links and user workflows|manual classification and link audit|restore exact root paths|
|root metadata sidecars (`*:Zone.Identifier`)|`generated/metadata/`|separate non-source metadata|original file and owner|none unless referenced|hash and sidecar inventory|restore original sidecar paths|
|`riscv64-toolchain.cmake`|`configs/toolchain/`|centralize build configuration only after consumer graph is known|all Makefiles/CMake/tool invocations|every compiler/config path reference|static consumer search; no rebuild in this goal|restore root path and references|

No row above is authorized for execution during Goal 1.

## Migration gates after this goal

Physical migration would require a separate user-authorized goal, then: freeze a new manifest; resolve every `UNKNOWN_DO_NOT_TOUCH` that blocks a move; copy rather than move; update commands and links; validate hashes and build/run path resolution; run the phase verifiers; obtain explicit approval; only then consider removing obsolete copies. Until then, the current layout is the only writable source of truth.
