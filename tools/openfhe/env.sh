#!/usr/bin/env bash
set -euo pipefail

repo_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
variant=${OPENFHE_VARIANT:-current}
case "$variant" in
  current|rvv) prefix="$repo_root/openfhe-install" ;;
  baseline) prefix="$repo_root/openfhe-install-baseline" ;;
  scalar|clang18) prefix="$repo_root/openfhe-install-clang18" ;;
  purescalar) prefix="$repo_root/openfhe-install-purescalar" ;;
  *) echo "unknown OPENFHE_VARIANT: $variant" >&2; exit 2 ;;
esac
export OPENFHE_VARIANT="$variant"
export OPENFHE_ROOT="$prefix"
export OPENFHE_INSTALL="$prefix"
if [[ -n "${CMAKE_PREFIX_PATH:-}" ]]; then
  export CMAKE_PREFIX_PATH="$prefix:$CMAKE_PREFIX_PATH"
else
  export CMAKE_PREFIX_PATH="$prefix"
fi
echo "OPENFHE_VARIANT=$OPENFHE_VARIANT"
echo "OPENFHE_ROOT=$OPENFHE_ROOT"
