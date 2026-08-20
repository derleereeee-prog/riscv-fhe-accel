#!/usr/bin/env bash
set -euo pipefail
root=$(git rev-parse --show-toplevel)
in=${1:-"$root/worklog/analysis/ara2_0707_0712_filesystem_manifest_2026-08-17.tsv"}
out=${2:-"$root/worklog/analysis/ara2_0707_0712_move_matrix_2026-08-17.tsv"}
mkdir -p "$(dirname "$out")"
{
  printf '# Proposed target only; no file is moved by this generator.\n'
  printf 'path\tkind\tproposed_target\taction_gate\tstatus\n'
  tail -n +3 "$in" | while IFS=$'\t' read -r date kind size sha path status; do
    case "$kind" in
      report) target="archive/2026-07-07_to-2026-07-12/reports/$path"; gate=LINKS_AND_ABSOLUTE_PATHS_VERIFIED ;;
      result) target="archive/2026-07-07_to-2026-07-12/results/$path"; gate=CONFIG_BINARY_LOG_BINDING_VERIFIED ;;
      ara_log) target="archive/2026-07-07_to-2026-07-12/logs/$path"; gate=WHOLE_RUN_DIRECTORY_PRESERVED ;;
      script) target="hardware_baseline/scripts/$path"; gate=KEEP_CANONICAL_ACTIVE_PATH ;;
      method) target="hardware_baseline/$(basename "$path")"; gate=KEEP_CANONICAL_ACTIVE_PATH ;;
      *) target=UNKNOWN; gate=UNKNOWN_DO_NOT_DELETE ;;
    esac
    printf '%s\t%s\t%s\t%s\tUNKNOWN_DO_NOT_DELETE\n' "$path" "$kind" "$target" "$gate"
  done
} >"$out"
