#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
apps="$root/external_repos/ara/apps"
out="${1:?pass an existing staircase run directory}"
sim="$root/external_repos/ara/hardware/build_ntt_v5_refactor_trace/verilator/Vara_tb_verilator"
clang="${RISCV_CC_BIN:-clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu}"
objdump="${RISCV_OBJDUMP_BIN:-/usr/lib/llvm-18/bin/llvm-objdump}"
strip="${RISCV_STRIP_BIN:-/usr/lib/llvm-18/bin/llvm-strip}"
py="${PYTHON_BIN:-$root/.venv-ara/bin/python}"

for variant in B0 S1 S2 S3; do
  defs="-DARA_FORWARD_ONLY_TRACE"
  [[ "$variant" == S1 || "$variant" == S2 || "$variant" == S3 ]] && defs+=" -DNTT_BRANCHLESS_C1"
  [[ "$variant" == S2 || "$variant" == S3 ]] && defs+=" -DNTT_BRANCHLESS_C2"
  [[ "$variant" == S3 ]] && defs+=" -DNTT_BRANCHLESS_C3"
  (
    cd "$apps"
    make -B bin/fhe_ntt_openfhe_n1024 config=2_lanes_512 PYTHON="$py" \
      RISCV_CC="$clang" RISCV_OBJDUMP="$objdump" RISCV_STRIP="$strip" \
      ENV_DEFINES="$defs"
  ) >"$out/observer_${variant}_build.log" 2>&1
  cp "$apps/bin/fhe_ntt_openfhe_n1024" "$out/observer_${variant}.elf"
  "$sim" -l "ram,$out/observer_${variant}.elf,elf" >"$out/observer_${variant}.log" 2>&1
done

python3 "$root/research/ara_ntt_branchless_correction/summarize_observer.py" "$out"
