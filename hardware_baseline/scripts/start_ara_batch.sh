#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
ARA_APPS_DIR="$ROOT_DIR/external_repos/ara/apps"
ARA_HW_DIR="$ROOT_DIR/external_repos/ara/hardware"
LOG_DIR="$ROOT_DIR/hardware_baseline/logs/ara_$(date +%Y%m%d_%H%M%S)"

mkdir -p "$LOG_DIR"

CONFIG="${CONFIG:-2_lanes_512}"
VERIL_PATH="${VERIL_PATH:-/usr/bin}"
VERILATOR_ROOT="${VERILATOR_ROOT:-/tmp/verilator-root}"
PYTHON="${PYTHON:-$ROOT_DIR/.venv-ara/bin/python}"
RISCV_CC="${RISCV_CC:-clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu}"
RISCV_OBJDUMP="${RISCV_OBJDUMP:-/usr/lib/llvm-18/bin/llvm-objdump}"
RISCV_STRIP="${RISCV_STRIP:-/usr/lib/llvm-18/bin/llvm-strip}"

echo "Ara logs: $LOG_DIR"
echo "Config  : $CONFIG"

check_file() {
  local path="$1"
  if [[ ! -e "$path" ]]; then
    echo "Missing: $path" >&2
    exit 1
  fi
}

check_file "$ARA_HW_DIR/Makefile"
check_file "$ARA_APPS_DIR/Makefile"

build_app() {
  local app="$1"
  local def_args="${2:-}"
  local log="$LOG_DIR/build_${app}.log"

  echo "[build] $app"
  if [[ -n "$def_args" ]]; then
    (cd "$ARA_APPS_DIR" && make "bin/$app" "config=$CONFIG" "def_args_${app}=$def_args" "PYTHON=$PYTHON" "RISCV_CC=$RISCV_CC" "RISCV_OBJDUMP=$RISCV_OBJDUMP" "RISCV_STRIP=$RISCV_STRIP") >"$log" 2>&1
  else
    (cd "$ARA_APPS_DIR" && make "bin/$app" "config=$CONFIG" "PYTHON=$PYTHON" "RISCV_CC=$RISCV_CC" "RISCV_OBJDUMP=$RISCV_OBJDUMP" "RISCV_STRIP=$RISCV_STRIP") >"$log" 2>&1
  fi
  echo "  log: $log"
}

run_app() {
  local app="$1"
  local log="$LOG_DIR/run_${app}.log"
  local pidfile="$LOG_DIR/run_${app}.pid"

  echo "[run] $app"
  nohup bash -lc "cd '$ARA_HW_DIR' && VERILATOR_ROOT='$VERILATOR_ROOT' app='$app' make simv config='$CONFIG' veril_path='$VERIL_PATH'" >"$log" 2>&1 &
  echo $! >"$pidfile"
  echo "  pid: $(cat "$pidfile")"
  echo "  log: $log"
}

# 当前 Ara 主线：这几条是真正和硬件 baseline 对齐的
build_app "fhe_barrett" "4096"
build_app "fhe_ntt_bfly" "4096"
build_app "fhe_auto_precomp" "4096 257"
build_app "fhe_auto_2d" "4096 257"
build_app "fhe_barrett_gem5_like"
build_app "fhe_auto_precomp_gem5_like"
build_app "fhe_evaladd_like"
build_app "fhe_evalmult_pt_like"
build_app "fhe_evalrotate_like"
build_app "fhe_matvec_like"
build_app "fhe_tfhe_bootstrap_like"
build_app "fhe_copy_layout"
build_app "fhe_moddown_step"
build_app "fhe_fastks_inner"
build_app "fhe_modadd_direct"
build_app "fhe_poly_mac_direct"
build_app "fhe_signed_decomp_direct"
build_app "fhe_switch_crt_basis_direct"

run_app "fhe_barrett"
run_app "fhe_ntt_bfly"
run_app "fhe_auto_precomp"
run_app "fhe_auto_2d"
run_app "fhe_barrett_gem5_like"
run_app "fhe_auto_precomp_gem5_like"
run_app "fhe_evaladd_like"
run_app "fhe_evalmult_pt_like"
run_app "fhe_evalrotate_like"
run_app "fhe_matvec_like"
run_app "fhe_tfhe_bootstrap_like"
run_app "fhe_copy_layout"
run_app "fhe_moddown_step"
run_app "fhe_fastks_inner"
run_app "fhe_modadd_direct"
run_app "fhe_poly_mac_direct"
run_app "fhe_signed_decomp_direct"
run_app "fhe_switch_crt_basis_direct"

echo
echo "Started Ara batch."
echo "Logs: $LOG_DIR"
