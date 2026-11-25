#!/usr/bin/env bash
set -euo pipefail
base=$(cd -- "$(dirname -- "$0")" && pwd)
mode=$1
layer=$2
run_id=$3
[[ "$mode" == preflight || "$mode" == measure ]]
[[ "$layer" =~ ^[123]$ && "$run_id" =~ ^[a-zA-Z0-9_-]+$ ]]
if [[ "$mode" == measure ]]; then
    exec 9>"$base/measurement.lock"
    flock -n 9
fi
test ! -e "$base/runs/$run_id"
exec /usr/bin/time -v -o "$base/runs/$run_id.host-time.txt" \
    bwrap --unshare-user --die-with-parent --ro-bind "$base/runtime" / \
    --dev /dev --proc /proc --tmpfs /tmp \
    --ro-bind "$base/checkout" /repo --ro-bind "$base/assets" /assets \
    --ro-bind "$base/gem5.opt" /sim/gem5.opt --bind "$base/runs" /out \
    --unsetenv LD_LIBRARY_PATH --setenv PYTHONDONTWRITEBYTECODE 1 \
    --chdir /repo/standalone/reproduction/cham_hmvp \
    /usr/bin/python3 analysis/network_application/reproduce_mnist.py "$mode" \
    --assets /assets --layer "$layer" --output "/out/$run_id" --gem5 /sim/gem5.opt
