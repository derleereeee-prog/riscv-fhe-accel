#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
ARA_HW_DIR="$ROOT_DIR/external_repos/ara/hardware"
LOG_DIR="${1:-$ROOT_DIR/hardware_baseline/logs/ara_limited_$(date +%Y%m%d_%H%M%S)}"

CONFIG="${CONFIG:-2_lanes_512}"
VERIL_PATH="${VERIL_PATH:-/usr/bin}"
VERILATOR_ROOT="${VERILATOR_ROOT:-/tmp/verilator-root}"
TIMEOUT_SEC="${TIMEOUT_SEC:-900}"
MAX_JOBS="${MAX_JOBS:-2}"

mkdir -p "$LOG_DIR"

apps=(
  fhe_barrett
  fhe_ntt_bfly
  fhe_auto_precomp
  fhe_auto_2d
  fhe_barrett_gem5_like
  fhe_auto_precomp_gem5_like
  fhe_evaladd_like
  fhe_evalmult_pt_like
  fhe_evalrotate_like
  fhe_matvec_like
  fhe_tfhe_bootstrap_like
  fhe_copy_layout
  fhe_moddown_step
  fhe_fastks_inner
  fhe_modadd_direct
  fhe_poly_mac_direct
  fhe_signed_decomp_direct
  fhe_switch_crt_basis_direct
)

echo "Ara limited logs: $LOG_DIR"
echo "Config          : $CONFIG"
echo "Timeout/app     : ${TIMEOUT_SEC}s"
echo "Max jobs        : $MAX_JOBS"
echo "Started         : $(date -Is)"

running=0

run_one() {
  local app="$1"
  local log="$LOG_DIR/run_${app}.log"
  local status="$LOG_DIR/status_${app}.txt"

  echo "RUNNING $(date -Is)" >"$status"
  if timeout "$TIMEOUT_SEC" make -C "$ARA_HW_DIR" simv "app=$app" "config=$CONFIG" "veril_path=$VERIL_PATH" "VERILATOR_ROOT=$VERILATOR_ROOT" >"$log" 2>&1; then
    echo "PASS $(date -Is)" >"$status"
  else
    local rc=$?
    echo "FAIL rc=$rc $(date -Is)" >"$status"
  fi
}

for app in "${apps[@]}"; do
  echo "[run] $app"
  run_one "$app" &
  running=$((running + 1))
  if (( running >= MAX_JOBS )); then
    wait -n
    running=$((running - 1))
  fi
done

while (( running > 0 )); do
  wait -n
  running=$((running - 1))
done

echo "Finished: $(date -Is)"
