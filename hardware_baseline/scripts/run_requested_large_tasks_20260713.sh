#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
APPS_DIR="$ROOT_DIR/external_repos/ara/apps"
HW_DIR="$ROOT_DIR/external_repos/ara/hardware"
CONFIG="${CONFIG:-2_lanes_512}"
PYTHON="${PYTHON:-$ROOT_DIR/.venv-ara/bin/python}"
RISCV_CC="${RISCV_CC:-clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu}"
RISCV_OBJDUMP="${RISCV_OBJDUMP:-/usr/lib/llvm-18/bin/llvm-objdump}"
RISCV_STRIP="${RISCV_STRIP:-/usr/lib/llvm-18/bin/llvm-strip}"
RUN_DIR="${RUN_DIR:-$ROOT_DIR/hardware_baseline/logs/ara_requested_large_20260713_$(date +%H%M%S)}"

mkdir -p "$RUN_DIR"
echo "RUN_DIR=$RUN_DIR"

build() {
  local app="$1"
  local defines="$2"
  (cd "$APPS_DIR" && make -B "bin/$app" config="$CONFIG" \
    PYTHON="$PYTHON" RISCV_CC="$RISCV_CC" \
    RISCV_OBJDUMP="$RISCV_OBJDUMP" RISCV_STRIP="$RISCV_STRIP" \
    ENV_DEFINES="$defines") >"$RUN_DIR/build_${app}.log" 2>&1
}

run() {
  local app="$1"
  local tag="$2"
  echo "[$(date -Is)] START $tag" | tee -a "$RUN_DIR/status.log"
  (cd "$HW_DIR" && VERILATOR_ROOT=/tmp/verilator-root app="$app" \
    make simv config="$CONFIG" veril_path=/usr/bin) \
    >"$RUN_DIR/run_${tag}.log" 2>&1
  echo "[$(date -Is)] END $tag" | tee -a "$RUN_DIR/status.log"
}

build fhe_poly_mac_direct "-DFHE_N=1024 -DFHE_DIAGS=16 -DFHE_REPS=1"
run fhe_poly_mac_direct poly_mac_n1024_diags16

build fhe_moddown_step "-DFHE_N=1024 -DFHE_SIZEQ=3"
run fhe_moddown_step moddown_n1024_sizeq3

echo "[$(date -Is)] ALL_DONE" | tee -a "$RUN_DIR/status.log"
