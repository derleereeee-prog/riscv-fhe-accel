#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BENCH_DIR="$ROOT_DIR/benchmark"
LOG_DIR="$BENCH_DIR/logs/$(date +%Y%m%d_%H%M%S)"

mkdir -p "$LOG_DIR"

echo "Logs: $LOG_DIR"

check_file() {
  local path="$1"
  if [[ ! -e "$path" ]]; then
    echo "Missing: $path" >&2
    exit 1
  fi
}

check_file "$BENCH_DIR/matvec_data_rvv/cc.bin"
check_file "$BENCH_DIR/matvec_data_scalar/cc.bin"
check_file "$BENCH_DIR/tfhe_data/cc.bin"

run_job() {
  local name="$1"
  local cmd="$2"
  local log="$LOG_DIR/${name}.log"
  local pidfile="$LOG_DIR/${name}.pid"

  echo "[start] $name"
  nohup bash -lc "cd '$BENCH_DIR' && $cmd" >"$log" 2>&1 &
  echo $! >"$pidfile"
  echo "  pid: $(cat "$pidfile")"
  echo "  log: $log"
}

# 已确认跑完并对上历史结果的，不再默认重跑：
# - ks_profile

# 明早默认启动：当前还需要补齐/复核的主线
run_job "matvec_rvv" "make run_rvv_matvec_load"
run_job "rotate_rvv" "make run_rvv_rotate"
run_job "pmul_rvv" "make run_rvv_pmul"
run_job "add_rvv" "make run_rvv_add"
run_job "tfhe_gate_rvv" "make run_rvv_blindrotate_load"
run_job "tfhe_core_rvv" "make run_rvv_tfhe_core"
run_job "signed_decomp_rvv" "make run_rvv_signed_decomp"
run_job "tfhe_core_decomp_rvv" "make run_rvv_tfhe_core_decomp"

# 如需完整对照，可手动打开下面这些
# run_job "matvec_scalar" "make run_scalar_matvec_load"
# run_job "rotate_scalar" "make run_scalar_rotate"
# run_job "pmul_scalar" "make run_scalar_pmul"
# run_job "add_scalar" "make run_scalar_add"
# run_job "tfhe_gate_scalar" "make run_scalar_blindrotate"

echo
echo "Started."
echo "Use ./benchmark/scripts/watch_bench.sh <log> '<pattern>' to watch a job."
