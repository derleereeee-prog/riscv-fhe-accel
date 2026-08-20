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
RUN_DIR="${RUN_DIR:-$ROOT_DIR/hardware_baseline/logs/ara_split_20260713_$(date +%H%M%S)}"

mkdir -p "$RUN_DIR"
echo "RUN_DIR=$RUN_DIR"

build() {
  local app="$1"
  local defines="$2"
  (cd "$APPS_DIR" && make -B "bin/$app" config="$CONFIG" \
    PYTHON="$PYTHON" RISCV_CC="$RISCV_CC" \
    RISCV_OBJDUMP="$RISCV_OBJDUMP" RISCV_STRIP="$RISCV_STRIP" \
    ENV_DEFINES="$defines") >"$RUN_DIR/build_${app}_$(echo "$defines" | tr ' -=' '___').log" 2>&1
}

run() {
  local app="$1"
  local tag="$2"
  echo "[$(date -Is)] START $tag app=$app" | tee -a "$RUN_DIR/status.log"
  (cd "$HW_DIR" && VERILATOR_ROOT=/tmp/verilator-root app="$app" \
    make simv config="$CONFIG" veril_path=/usr/bin) \
    >"$RUN_DIR/run_${tag}.log" 2>&1
  echo "[$(date -Is)] END $tag status=$?" | tee -a "$RUN_DIR/status.log"
}

# NTT scale experiment: same KL/Pease algorithm, N=1024, small-q smoke.
build fhe_ntt_kl_pease "-DFHE_N=1024 -DFHE_REPS=1"
run fhe_ntt_kl_pease ntt_kl_pease_n1024

# Poly MAC scale/dataflow experiment: fixed N, vary diagonal count.
for diags in 1 4 16; do
  build fhe_poly_mac_direct "-DFHE_N=256 -DFHE_DIAGS=$diags -DFHE_REPS=1"
  run fhe_poly_mac_direct "poly_mac_n256_diags${diags}"
done

# ModDown scale/dataflow experiment: fixed N, vary tower count.
for sizeq in 1 3 7; do
  build fhe_moddown_step "-DFHE_N=256 -DFHE_SIZEQ=$sizeq"
  run fhe_moddown_step "moddown_n256_sizeq${sizeq}"
done

echo "[$(date -Is)] ALL_DONE" | tee -a "$RUN_DIR/status.log"
