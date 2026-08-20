#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
in="$root/worklog/analysis/roofline_barrett_0727_0810_manifest_2026-08-17.tsv"
out="$root/worklog/analysis/roofline_barrett_0727_0810_scope_2026-08-17.tsv"
awk -F '\t' 'BEGIN{OFS="\t"} /^#/{next} NR==2{print "audit_date","kind","mtime","path","scope","status";next} {d=substr($4,1,10); scope=(d >= "2026-07-27" && d <= "2026-08-10" ? "IN_WINDOW" : (d > "2026-08-10" ? "POST_WINDOW_RETAIN" : "PRE_WINDOW_RETAIN")); print $1,$2,$4,$6,scope,"UNKNOWN_DO_NOT_DELETE"}' "$in" >"$out"
printf '%s\n' "$out"
