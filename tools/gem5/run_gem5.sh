#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
model_dir="$repo_root/gem5-model"
output_root="$repo_root/runs/development/gem5"
gem5_bin="${GEM5_BIN:-$repo_root/../gem5.opt}"
run_id=""
workload=""
mode=""
vlen="512"
simd_ldst=""
simd_fus=""
declare -a workload_args=()

usage() {
  cat <<'EOF'
Usage: run_gem5.sh --check|--run --workload PATH [options] [-- workload-args...]
  --run-id ID          output subdirectory name (required for --run)
  --output-root PATH   development output root (default: runs/development/gem5)
  --gem5-bin PATH      gem5 executable (default: ../gem5.opt)
  --vlen N             RVV VLEN (default: 512)
  --simd-ldst N        optional model sensitivity override
  --simd-fus N         optional model sensitivity override
EOF
}

while (($#)); do
  case "$1" in
    --check|--run) mode="${1#--}"; shift ;;
    --run-id) [[ $# -ge 2 ]] || { usage >&2; exit 2; }; run_id=$2; shift 2 ;;
    --output-root) [[ $# -ge 2 ]] || { usage >&2; exit 2; }; output_root=$2; shift 2 ;;
    --gem5-bin) [[ $# -ge 2 ]] || { usage >&2; exit 2; }; gem5_bin=$2; shift 2 ;;
    --workload) [[ $# -ge 2 ]] || { usage >&2; exit 2; }; workload=$2; shift 2 ;;
    --vlen) [[ $# -ge 2 ]] || { usage >&2; exit 2; }; vlen=$2; shift 2 ;;
    --simd-ldst) [[ $# -ge 2 ]] || { usage >&2; exit 2; }; simd_ldst=$2; shift 2 ;;
    --simd-fus) [[ $# -ge 2 ]] || { usage >&2; exit 2; }; simd_fus=$2; shift 2 ;;
    --) shift; workload_args=("$@"); break ;;
    -h|--help) usage; exit 0 ;;
    *)
      # Legacy Makefile recipes historically appended workload arguments after
      # the binary.  Once --workload has been consumed, retain those arguments
      # for the simulated program instead of creating a local m5out directory.
      if [[ -n "$workload" ]]; then workload_args+=("$1"); shift
      else echo "unknown option: $1" >&2; usage >&2; exit 2; fi
      ;;
  esac
done

[[ -n "$mode" ]] || { echo 'must choose --check or --run' >&2; exit 2; }
[[ -n "$workload" ]] || { echo '--workload is required' >&2; exit 2; }
[[ -x "$gem5_bin" ]] || { echo "gem5 binary is not executable: $gem5_bin" >&2; exit 1; }
[[ -f "$model_dir/main.py" && -f "$model_dir/caches.py" && -f "$model_dir/func_units.py" ]] || { echo 'gem5 model files are incomplete' >&2; exit 1; }
[[ -x "$workload" ]] || { echo "workload is not executable: $workload" >&2; exit 1; }
if [[ -n "$run_id" && ( "$run_id" == */* || "$run_id" == .* || "$run_id" == *..* ) ]]; then
  echo 'unsafe run-id' >&2; exit 2
fi

echo "model_dir=$model_dir"
echo "model_main_sha256=$(sha256sum "$model_dir/main.py" | awk '{print $1}')"
echo "model_caches_sha256=$(sha256sum "$model_dir/caches.py" | awk '{print $1}')"
echo "model_func_units_sha256=$(sha256sum "$model_dir/func_units.py" | awk '{print $1}')"
echo "gem5_bin=$gem5_bin"
gem5_version=$($gem5_bin --version 2>&1 | grep -m1 -E 'gem5 version|gem5 [0-9]+\.' || true)
echo "gem5_version=${gem5_version:-UNAVAILABLE_FROM_BINARY; historical logs report 24.1.0.2}"
echo "vlen=$vlen"
echo "workload=$workload"
echo "output_root=$output_root"
if [[ -n "$simd_ldst" ]]; then echo "simd_ldst=$simd_ldst"; fi
if [[ -n "$simd_fus" ]]; then echo "simd_fus=$simd_fus"; fi

if [[ "$mode" == check ]]; then
  echo 'CHECK=PASS'
  exit 0
fi

[[ -n "$run_id" ]] || { echo '--run-id is required for --run' >&2; exit 2; }
out="$output_root/$run_id"
[[ ! -e "$out" ]] || { echo "refusing to overwrite existing output: $out" >&2; exit 1; }
mkdir -p "$out"
declare -a model_args=("$model_dir/main.py" "$workload")
[[ -n "$simd_ldst" ]] && model_args+=(--simd-ldst "$simd_ldst")
[[ -n "$simd_fus" ]] && model_args+=(--simd-fus "$simd_fus")
[[ -n "$vlen" ]] && model_args+=(--vlen "$vlen")
exec "$gem5_bin" -d "$out" "${model_args[@]}" "${workload_args[@]}"
