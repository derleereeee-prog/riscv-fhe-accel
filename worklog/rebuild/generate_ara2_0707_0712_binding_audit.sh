#!/usr/bin/env bash
set -euo pipefail
root=$(git rev-parse --show-toplevel)
out=${1:-"$root/worklog/analysis/ara2_0707_0712_binding_audit_2026-08-17.tsv"}
apps=(fhe_auto_2d fhe_auto_precomp fhe_auto_precomp_gem5_like fhe_barrett fhe_barrett_gem5_like fhe_copy_layout fhe_evaladd_like fhe_evalmult_pt_like fhe_evalrotate_like fhe_fastks_inner fhe_matvec_like fhe_modadd_direct fhe_moddown_step fhe_ntt_bfly fhe_ntt_full fhe_ntt_kl_pease fhe_poly_mac_direct fhe_signed_decomp_direct fhe_switch_crt_basis_direct fhe_tfhe_bootstrap_like)
mkdir -p "$(dirname "$out")"
exec >"$out"
printf '# Generated 2026-08-17; current-state binding only; stage identity is not asserted.\n'
printf 'audit_date\tapp\tstage_log_count\tstage_log_paths\telf_exists\telf_size\telf_mtime\telf_sha256\tsource_file_count\tsource_tree_sha256\tgenerated_file_count\tstatus\n'
for app in "${apps[@]}"; do
  mapfile -t logs < <(find "$root/hardware_baseline/logs" -type f -name "run_${app}.log" ! -path '*20260713*' -printf '%p\n' | sort)
  log_count=${#logs[@]}
  log_paths=NONE
  if (( log_count )); then log_paths=$(printf '%s,' "${logs[@]}" | sed 's/,$//' | sed "s#$root/##g"); fi
  elf="$root/external_repos/ara/apps/bin/$app"
  if [[ -f $elf ]]; then elf_exists=YES; elf_size=$(stat -c %s "$elf"); elf_mtime=$(stat -c %y "$elf"); elf_sha=$(sha256sum "$elf" | cut -d' ' -f1); else elf_exists=NO; elf_size=NA; elf_mtime=NA; elf_sha=NA; fi
  src="$root/external_repos/ara/apps/$app"
  source_count=$(find "$src" -type f ! -name '*.o' ! -name 'data.S' ! -path '*/bin/*' 2>/dev/null | wc -l)
  source_hash=$(find "$src" -type f ! -name '*.o' ! -name 'data.S' ! -path '*/bin/*' -printf '%P\n' 2>/dev/null | sort | while read -r p; do sha256sum "$src/$p"; done | sha256sum | cut -d' ' -f1)
  generated_count=$(find "$src" -type f \( -name '*.o' -o -name 'data.S' \) 2>/dev/null | wc -l)
  status=UNKNOWN_DO_NOT_DELETE
  if (( log_count == 0 )); then status=NO_STAGE_LOG_FOUND; fi
  printf '2026-08-17\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$app" "$log_count" "$log_paths" "$elf_exists" "$elf_size" "$elf_mtime" "$elf_sha" "$source_count" "$source_hash" "$generated_count" "$status"
done
