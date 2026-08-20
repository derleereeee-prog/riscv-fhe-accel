#!/usr/bin/env bash
set -euo pipefail
root=$(git rev-parse --show-toplevel)
out=${1:-"$root/worklog/analysis/poly_mac_0713_0718_external_binding_2026-08-17.tsv"}
mkdir -p "$(dirname "$out")"
exec >"$out"
printf '# Current external binding; historical identity is not asserted.\n'
printf 'audit_date\tkind\tsize_bytes\tmtime\tsha256\tpath\tstatus\n'
find "$root/external_repos/ara/apps" -maxdepth 1 \( -name 'fhe_poly_mac_direct*' -o -name 'fhe_fastks_direct*' \) -print0 | sort -z | while IFS= read -r -d '' p; do
  if [[ -d $p ]]; then find "$p" -type f -print0; else printf '%s\0' "$p"; fi
done | sort -z -u | while IFS= read -r -d '' f; do
  printf '2026-08-17\tapp_or_elf\t%s\t%s\t%s\t%s\tUNKNOWN_DO_NOT_DELETE\n' "$(stat -c %s "$f")" "$(stat -c %y "$f")" "$(sha256sum "$f" | cut -d' ' -f1)" "${f#$root/}"
done
for f in external_repos/ara/hardware/tb/verilator/ara_tb.cpp external_repos/ara/hardware/tb/ara_tb_verilator.sv external_repos/ara/config/2_lanes_512.mk; do
  if [[ -f $root/$f ]]; then printf '2026-08-17\trtl_or_config\t%s\t%s\t%s\t%s\tUNKNOWN_DO_NOT_DELETE\n' "$(stat -c %s "$root/$f")" "$(stat -c %y "$root/$f")" "$(sha256sum "$root/$f" | cut -d' ' -f1)" "$f"; fi
done
