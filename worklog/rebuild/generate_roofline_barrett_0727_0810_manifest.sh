#!/usr/bin/env bash
set -euo pipefail
root=$(git rev-parse --show-toplevel)
out=${1:-"$root/worklog/analysis/roofline_barrett_0727_0810_manifest_2026-08-17.tsv"}
mkdir -p "$(dirname "$out")"
exec >"$out"
printf '# Generated 2026-08-17; report/roofline_ara_fhe, ara_barrett_vminu_correction, and related group meeting/data assets. Mtime is not historical proof.\n'
printf 'audit_date\tkind\tsize_bytes\tmtime\tsha256\tpath\tstatus\n'
roots=(report/roofline_ara_fhe research/ara_barrett_vminu_correction report/group_meeting/REPORT_2026-08_ARA2_ROOFLINE_BARRETT_GROUP_MEETING.md)
for rel in "${roots[@]}"; do
  p="$root/$rel"
  if [[ -d $p ]]; then
    while IFS= read -r -d '' f; do
      case "$f" in
        */logs/*|*/runs/*) kind=run_artifact ;;
        */scripts/*|*.py|*.sh) kind=script ;;
        *.csv|*.json|*.png|*.svg) kind=data_or_figure ;;
        *.elf|*.dump|*.pyc) kind=generated_binary ;;
        *.md) kind=report ;;
        *) kind=other ;;
      esac
      printf '2026-08-17\t%s\t%s\t%s\t%s\t%s\tUNKNOWN_DO_NOT_DELETE\n' "$kind" "$(stat -c %s "$f")" "$(stat -c %y "$f")" "$(sha256sum "$f" | cut -d' ' -f1)" "${f#$root/}"
    done < <(find "$p" -type f -print0 | sort -z)
  elif [[ -f $p ]]; then
    printf '2026-08-17\treport\t%s\t%s\t%s\t%s\tUNKNOWN_DO_NOT_DELETE\n' "$(stat -c %s "$p")" "$(stat -c %y "$p")" "$(sha256sum "$p" | cut -d' ' -f1)" "$rel"
  fi
done
for f in data/ara_barrett_v6a5_scoreboard_generations.csv data/ara_barrett_v6a5_vlsu_requests.csv data/ara_barrett_v6a5_vlsu_responses.csv data/ara_barrett_v6a5e_scoreboard_generation_owner.csv; do
  [[ -f $root/$f ]] || continue
  printf '2026-08-17\tdata_or_figure\t%s\t%s\t%s\t%s\tUNKNOWN_DO_NOT_DELETE\n' "$(stat -c %s "$root/$f")" "$(stat -c %y "$root/$f")" "$(sha256sum "$root/$f" | cut -d' ' -f1)" "$f"
done
