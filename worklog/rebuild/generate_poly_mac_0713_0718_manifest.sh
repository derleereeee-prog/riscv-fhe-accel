#!/usr/bin/env bash
set -euo pipefail
root=$(git rev-parse --show-toplevel)
out=${1:-"$root/worklog/analysis/poly_mac_0713_0718_manifest_2026-08-17.tsv"}
mkdir -p "$(dirname "$out")"
exec >"$out"
printf '# Generated 2026-08-17; research/poly_mac excluding g2_barrett_tail (2026-07-23+). Mtime is not treated as historical proof.\n'
printf 'audit_date\tkind\tsize_bytes\tmtime\tsha256\tpath\tstatus\n'
find "$root/research/poly_mac" -type f ! -path "$root/research/poly_mac/g2_barrett_tail/*" -print0 | sort -z | while IFS= read -r -d '' f; do
  rel=${f#$root/}
  case "$rel" in
    research/poly_mac/logs/*) kind=log ;;
    research/poly_mac/scripts/*) kind=script ;;
    research/poly_mac/tests/*) kind=test ;;
    research/poly_mac/*.md) kind=report ;;
    research/poly_mac/*.c|research/poly_mac/*.h) kind=source ;;
    research/poly_mac/*) kind=artifact ;;
  esac
  printf '2026-08-17\t%s\t%s\t%s\t%s\t%s\tUNKNOWN_DO_NOT_DELETE\n' "$kind" "$(stat -c %s "$f")" "$(stat -c %y "$f")" "$(sha256sum "$f" | cut -d' ' -f1)" "$rel"
done
