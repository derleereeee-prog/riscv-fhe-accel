#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
out="$root/worklog/analysis/0815_ntt_moddown_mac_manifest_2026-08-17.tsv"
exec >"$out"
printf '# Files participating in 2026-08-15 convergence batch; mtime is not historical proof.\n'
printf 'audit_date\tkind\tsize_bytes\tmtime\tsha256\tpath\tstatus\n'
for d in research/ara_ntt_final_closeout research/ara_ntt_cross_butterfly_ilp research/ara_ntt_dependency_closure research/ara_moddown_ae_branchless_v1 research/ara_moddown_full_branchless_v2 research/ara_modular_mac_full_branchless_v1; do
  while IFS= read -r -d '' f; do
    case "$f" in
      */runs/*|*/run.log|*/full_*_run_*.log) kind=run_artifact;;
      */scripts/*|*.py|*.sh) kind=script;;
      *.csv|*.json|*.svg|*.png|*.S) kind=data_or_source;;
      *.elf|*.dump|*.pyc|*/borrow_a1_host) kind=generated_binary;;
      *.md|*/README|*/RESULTS.md|*/FINAL_REPORT.md|*/AUDIT.md) kind=report;;
      *) kind=other;;
    esac
    printf '2026-08-17\t%s\t%s\t%s\t%s\t%s\tUNKNOWN_DO_NOT_DELETE\n' "$kind" "$(stat -c %s "$f")" "$(stat -c %y "$f")" "$(sha256sum "$f" | cut -d' ' -f1)" "${f#$root/}"
  done < <(find "$root/$d" -type f -print0 | sort -z)
done
printf '%s\n' "$out" >&2
