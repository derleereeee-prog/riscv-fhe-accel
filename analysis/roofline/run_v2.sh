#!/usr/bin/env bash
set -euo pipefail
repo_root="$(cd "$(dirname "$0")/../.." && pwd)"
data_root="${ROOFLINE_DATA_ROOT:-$repo_root/archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/families/F01}"
run_id="${1:-$(date +%Y%m%d_%H%M%S)}"
output_root="${ROOFLINE_OUTPUT_ROOT:-$repo_root/runs/development/roofline/$run_id}"
python3 "$repo_root/analysis/roofline/validate_v2.py" --data-root "$data_root" --output-root "$output_root"
python3 "$repo_root/analysis/roofline/plot_v2.py" --data-root "$data_root" --output-root "$output_root"
echo "ROOFLINE_OUTPUT_ROOT=$output_root"
