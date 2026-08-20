#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
ARA_HW_DIR="$ROOT_DIR/external_repos/ara/hardware"
LOG_DIR="${1:-$ROOT_DIR/hardware_baseline/logs/ara_seq_$(date +%Y%m%d_%H%M%S)}"

CONFIG="${CONFIG:-2_lanes_512}"
VERIL_PATH="${VERIL_PATH:-/usr/bin}"
VERILATOR_ROOT="${VERILATOR_ROOT:-/tmp/verilator-root}"
TIMEOUT_SEC="${TIMEOUT_SEC:-0}"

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

echo "Ara sequential logs: $LOG_DIR"
echo "Config             : $CONFIG"
if [[ "$TIMEOUT_SEC" == "0" ]]; then
  echo "Timeout/app        : none"
else
  echo "Timeout/app        : ${TIMEOUT_SEC}s"
fi
echo "Started            : $(date -Is)"

for app in "${apps[@]}"; do
  log="$LOG_DIR/run_${app}.log"
  status="$LOG_DIR/status_${app}.txt"
  echo "[run] $app"
  echo "RUNNING $(date -Is)" >"$status"
  set +e
  if [[ "$TIMEOUT_SEC" == "0" ]]; then
    make -C "$ARA_HW_DIR" simv "app=$app" "config=$CONFIG" "veril_path=$VERIL_PATH" "VERILATOR_ROOT=$VERILATOR_ROOT" >"$log" 2>&1
    rc=$?
  else
    timeout "$TIMEOUT_SEC" make -C "$ARA_HW_DIR" simv "app=$app" "config=$CONFIG" "veril_path=$VERIL_PATH" "VERILATOR_ROOT=$VERILATOR_ROOT" >"$log" 2>&1
    rc=$?
  fi
  set -e
  if [[ "$rc" == "0" ]]; then
    echo "PASS $(date -Is)" >"$status"
    echo "  pass: $log"
  else
    echo "FAIL rc=$rc $(date -Is)" >"$status"
    echo "  fail: $log"
  fi
done

echo "Finished: $(date -Is)"
