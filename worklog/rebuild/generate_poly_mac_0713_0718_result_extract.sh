#!/usr/bin/env bash
set -euo pipefail
root=$(git rev-parse --show-toplevel)
out=${1:-"$root/worklog/analysis/poly_mac_0713_0718_result_extract_2026-08-17.tsv"}
mkdir -p "$(dirname "$out")"
exec >"$out"
printf '# Raw extraction 2026-08-17; no inferred success.\n'
printf 'log_path\tN\tdigits\tsizeQ\tsizeQl\tsizeP\toutTowers\tmode\tscalar_cycles\tsw_cycles\thw_cycles\tcorrectness\tstatus\n'
find "$root/research/poly_mac/logs" -type f -name '*.log' ! -path '*g2_barrett_tail*' -print0 | sort -z | while IFS= read -r -d '' f; do
  n=$(sed -n 's/.*N=\([0-9][0-9]*\).*/\1/p' "$f" | tail -1); n=${n:-NA}
  digits=$(sed -n 's/.*digits=\([0-9][0-9]*\).*/\1/p' "$f" | tail -1); digits=${digits:-NA}
  q=$(sed -n 's/.*sizeQ=\([0-9][0-9]*\).*/\1/p' "$f" | tail -1); q=${q:-NA}
  ql=$(sed -n 's/.*sizeQl=\([0-9][0-9]*\).*/\1/p' "$f" | tail -1); ql=${ql:-NA}
  p=$(sed -n 's/.*sizeP=\([0-9][0-9]*\).*/\1/p' "$f" | tail -1); p=${p:-NA}
  ot=$(sed -n 's/.*outTowers=\([0-9][0-9]*\).*/\1/p' "$f" | tail -1); ot=${ot:-NA}
  mode=$(sed -n 's/.*mode=\([0-9][0-9]*\).*/\1/p' "$f" | tail -1); mode=${mode:-NA}
  scalar=$(sed -n 's/.*\[scalar-sw-cycles\]:[[:space:]]*\([0-9][0-9]*\).*/\1/p' "$f" | tail -1); scalar=${scalar:-NA}
  sw=$(sed -n 's/.*\[sw-cycles\]:[[:space:]]*\([0-9][0-9]*\).*/\1/p' "$f" | tail -1); sw=${sw:-NA}
  hw=$(sed -n 's/.*\[hw-cycles\]:[[:space:]]*\([0-9][0-9]*\).*/\1/p' "$f" | tail -1); hw=${hw:-NA}
  if grep -q 'Core Test .*SUCCESS\|SUCCESS\.' "$f"; then corr=SUCCESS; elif grep -q 'Core Test .*FAILED\|mismatch\|FAIL' "$f"; then corr=FAILED; else corr=UNKNOWN; fi
  if [[ $hw != NA && $corr == SUCCESS ]]; then st=VALID_COUNTER_SUCCESS; elif [[ $corr == FAILED ]]; then st=FAILED_OR_MISMATCH; else st=INCOMPLETE_OR_UNKNOWN; fi
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "${f#$root/}" "$n" "$digits" "$q" "$ql" "$p" "$ot" "$mode" "$scalar" "$sw" "$hw" "$corr" "$st"
done
