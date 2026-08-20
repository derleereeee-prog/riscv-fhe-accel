#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
out="$root/worklog/analysis/0815_ntt_moddown_mac_results_2026-08-17.tsv"
printf '# Raw cycle/status extraction; no inferred normalization.\npath\tcase\trvv_forward_cycles\thw_cycles\tstatus\n' >"$out"
while IFS= read -r log; do
  rel="${log#$root/}"
  case_name="$(dirname "$rel")"
  forward="$(rg -o '\[rvv-forward-cycles\]:[[:space:]]*[0-9]+' "$log" | awk '{print $2}' | tail -1 || true)"
  cycles="$(rg -o '\[hw-cycles\]:[[:space:]]*[0-9]+' "$log" | awk '{print $2}' | tail -1 || true)"
  status=UNKNOWN_DO_NOT_DELETE
  rg -q 'Core Test \*\*\* SUCCESS \*\*\*|SUCCESS\.' "$log" && status=PASS
  rg -q 'Core Test \*\*\* FAILED|FAIL|ASSERT' "$log" && status=CHECK_FAILURE
  printf '%s\t%s\t%s\t%s\t%s\n' "$rel" "$case_name" "${forward:-}" "${cycles:-}" "$status" >>"$out"
done < <(find "$root/research/ara_ntt_final_closeout" "$root/research/ara_ntt_cross_butterfly_ilp" "$root/research/ara_ntt_dependency_closure" "$root/research/ara_moddown_ae_branchless_v1" "$root/research/ara_moddown_full_branchless_v2" "$root/research/ara_modular_mac_full_branchless_v1" -type f \( -name '*.log' -o -name 'run.log' \) | sort)
printf '%s\n' "$out"
