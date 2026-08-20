#!/usr/bin/env bash
set -euo pipefail
prefix=${1:-${OPENFHE_ROOT:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)/openfhe-install}}
config="$prefix/lib/OpenFHE/OpenFHEConfig.cmake"
[[ -f "$config" ]] || { echo "missing OpenFHEConfig.cmake: $prefix" >&2; exit 1; }
for f in libOPENFHEcore_static.a libOPENFHEpke_static.a libOPENFHEbinfhe_static.a; do
  [[ -f "$prefix/lib/$f" ]] || { echo "missing $f: $prefix" >&2; exit 1; }
done
grep -q 'BASE_OPENFHE_VERSION' "$config"
version=$(grep -m1 'BASE_OPENFHE_VERSION' "$config" | tr -d '\r')
flags=$(grep -m1 'OpenFHE_CXX_FLAGS' "$config" | tr -d '\r')
echo "prefix=$prefix"
echo "$version"
echo "$flags"
echo "status=PASS"
