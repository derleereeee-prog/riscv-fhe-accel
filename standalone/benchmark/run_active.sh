#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
mode=""
run_id=""
variant="${OPENFHE_VARIANT:-current}"
target="${BENCHMARK_TARGET:-small_rvv}"
workload="${BENCHMARK_WORKLOAD:-$repo_root/standalone/benchmark/bin/small_rvv/bench_pmul}"

usage() {
  cat <<'EOF'
Usage: standalone/benchmark/run_active.sh --check|--build|--run [options]
  --run-id ID       development run id (required for --run)
  --variant NAME    current|baseline|scalar|clang18|purescalar
  --target TARGET   make target for --build (default: small_rvv)
  --workload PATH   executable for --run (default: bin/small_rvv/bench_pmul)
EOF
}

while (($#)); do
  case "$1" in
    --check|--build|--run) mode="${1#--}"; shift ;;
    --run-id) run_id="${2:?missing --run-id value}"; shift 2 ;;
    --variant) variant="${2:?missing --variant value}"; shift 2 ;;
    --target) target="${2:?missing --target value}"; shift 2 ;;
    --workload) workload="${2:?missing --workload value}"; shift 2 ;;
    -h|--help) usage; exit 0 ;;
    *) echo "unknown option: $1" >&2; usage >&2; exit 2 ;;
  esac
done
[[ -n "$mode" ]] || { usage >&2; exit 2; }
if [[ "$run_id" == */* || "$run_id" == .* || "$run_id" == *..* ]]; then
  echo 'unsafe run-id' >&2; exit 2
fi

# Canonical OpenFHE selection; this only sets environment, never merges variants.
export OPENFHE_VARIANT="$variant"
source "$repo_root/tools/openfhe/env.sh" >/dev/null
export OPENFHE_RVV="$OPENFHE_ROOT"
echo "kernel_source=standalone/benchmark/*.cpp"
echo "supporting_sources=$repo_root/standalone/kernels/{ntt,pmul,automorph,decomp}"
echo "openfhe_variant=$OPENFHE_VARIANT"
echo "openfhe_prefix=$OPENFHE_ROOT"
echo "compiler=clang++ --target=riscv64-linux-gnu -march=rv64gcv"
echo "gem5_or_native=gem5 via tools/gem5/run_gem5.sh"
echo "output_root=$repo_root/runs/development/benchmark"

case "$mode" in
  check)
    make -C "$repo_root/standalone/benchmark" -n all >/dev/null
    echo 'BUILD_RESOLUTION=PASS'
    echo 'CHECK=PASS'
    ;;
  build)
    make -C "$repo_root/standalone/benchmark" "$target"
    echo "BUILD=PASS target=$target"
    ;;
  run)
    [[ -n "$run_id" ]] || { echo '--run-id is required for --run' >&2; exit 2; }
    [[ -x "$workload" ]] || { echo "workload is not executable: $workload" >&2; exit 1; }
    exec "$repo_root/tools/gem5/run_gem5.sh" --run --run-id "benchmark-$run_id" \
      --output-root "$repo_root/runs/development/benchmark" --workload "$workload"
    ;;
esac
