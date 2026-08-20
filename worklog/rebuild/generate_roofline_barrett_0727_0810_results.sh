#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
out="$root/worklog/analysis/roofline_barrett_0727_0810_results_2026-08-17.tsv"
printf '# path\tcase\ttrial\thw_cycles\tstatus\tmeta\n' >"$out"

while IFS= read -r log; do
  rel="${log#$root/}"
  case_name="$(basename "$(dirname "$log")")"
  trial="$(basename "$log" .log)"
  trial="${trial#run_}"
  cycles="$(rg -o '\[hw-cycles\]:[[:space:]]*[0-9]+' "$log" | awk '{print $2}' | tail -1 || true)"
  status=UNKNOWN_DO_NOT_DELETE
  rg -q 'Core Test \*\*\* SUCCESS \*\*\*|CEILING_PASS|PASS' "$log" && status=PASS
  rg -q 'FAIL|ASSERT|ERROR' "$log" && status=CHECK_FAILURE
  meta=""
  [[ -f "$(dirname "$log")/meta.env" ]] && meta="$(tr '\n' ';' <"$(dirname "$log")/meta.env")"
  printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$rel" "$case_name" "$trial" "${cycles:-}" "$status" "$meta" >>"$out"
done < <(find "$root/research/ara_barrett_vminu_correction/runs" "$root/report/roofline_ara_fhe/logs" -type f \( -name 'run_*.log' -o -name 'monitor*.log' -o -name 'v12*.log' \) | sort)

printf '%s\n' "$out"
