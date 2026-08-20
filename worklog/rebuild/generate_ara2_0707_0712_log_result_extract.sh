#!/usr/bin/env bash
set -euo pipefail
root=$(git rev-parse --show-toplevel)
out=${1:-"$root/worklog/analysis/ara2_0707_0712_log_result_extract_2026-08-17.tsv"}
mkdir -p "$(dirname "$out")"
exec >"$out"
printf '# Extracted 2026-08-17 from non-20260713 stage run logs; values are raw log fields.\n'
printf 'log_path\tapp\tscalar_sw_cycles\tsw_cycles\thw_cycles\ttohost\treturn_or_status\tclassification\n'
find "$root/hardware_baseline/logs" -type f -name 'run_fhe_*.log' ! -path '*20260713*' -print0 | sort -z | while IFS= read -r -d '' f; do
  app=$(basename "$f" .log | sed 's/^run_//')
  scalar=$(sed -n 's/.*\[scalar-sw-cycles\]:[[:space:]]*\([0-9-][0-9]*\).*/\1/p' "$f" | tail -1); scalar=${scalar:-NA}
  sw=$(sed -n 's/.*\[sw-cycles\]:[[:space:]]*\([0-9-][0-9]*\).*/\1/p' "$f" | tail -1); sw=${sw:-NA}
  hw=$(sed -n 's/.*\[hw-cycles\]:[[:space:]]*\([0-9-][0-9]*\).*/\1/p' "$f" | tail -1); hw=${hw:-NA}
  host=$(sed -n 's/.*tohost[=:][[:space:]]*\([^ ,]*\).*/\1/p' "$f" | tail -1); host=${host:-NA}
  rc=$(sed -n 's/.*\(return code\|exit code\|rc=\)[^0-9-]*\(-*[0-9][0-9]*\).*/\2/p' "$f" | tail -1); rc=${rc:-NA}
  if [[ $scalar != NA && $sw != NA && $hw != NA ]]; then cls=COUNTER_COMPLETE; elif [[ $host != NA || $rc != NA ]]; then cls=FAILED_OR_PARTIAL; else cls=NO_COUNTER_FIELDS; fi
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "${f#$root/}" "$app" "$scalar" "$sw" "$hw" "$host" "$rc" "$cls"
done
