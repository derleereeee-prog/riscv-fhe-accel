#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
apps="$root/external_repos/ara/apps"
sim="${ARA_SIM:-$root/external_repos/ara/hardware/build/verilator/Vara_tb_verilator}"
out="${NTT_BRANCHLESS_OUT:-$root/research/ara_ntt_branchless_correction/runs/$(date +%Y%m%d_%H%M%S)}"
clang="${RISCV_CC_BIN:-clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu}"
objdump="${RISCV_OBJDUMP_BIN:-/usr/lib/llvm-18/bin/llvm-objdump}"
strip="${RISCV_STRIP_BIN:-/usr/lib/llvm-18/bin/llvm-strip}"
py="${PYTHON_BIN:-$root/.venv-ara/bin/python}"

[[ -x "$sim" ]] || { echo "missing simulator: $sim" >&2; exit 2; }
mkdir -p "$out"

build_and_run() {
  local name="$1"
  local defs="$2"
  local dir="$out/$name"
  mkdir -p "$dir"
  (
    cd "$apps"
    make -B bin/fhe_ntt_openfhe_n1024 config=2_lanes_512 \
      PYTHON="$py" RISCV_CC="$clang" RISCV_OBJDUMP="$objdump" \
      RISCV_STRIP="$strip" ENV_DEFINES="$defs"
  ) >"$dir/build.log" 2>&1
  cp "$apps/bin/fhe_ntt_openfhe_n1024" "$dir/app.elf"
  cp "$apps/bin/fhe_ntt_openfhe_n1024.dump" "$dir/app.dump"
  printf 'variant=%s\ndefines=%s\n' "$name" "$defs" >"$dir/meta.env"
  "$sim" -l "ram,$dir/app.elf,elf" >"$dir/run.log" 2>&1
}

build_and_run B0 ""
build_and_run S1 "-DNTT_BRANCHLESS_C1"
build_and_run S2 "-DNTT_BRANCHLESS_C1 -DNTT_BRANCHLESS_C2"
build_and_run S3 "-DNTT_BRANCHLESS_C1 -DNTT_BRANCHLESS_C2 -DNTT_BRANCHLESS_C3"

python3 "$root/research/ara_ntt_branchless_correction/summarize.py" "$out"
printf 'results: %s/results.csv\n' "$out"
