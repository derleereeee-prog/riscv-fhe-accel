#!/usr/bin/env bash
# Print historical source->path-reference edges without touching project files.
# The output is intentionally line-oriented so a future relocation can update
# every recorded command, source include and document before a move occurs.
set -euo pipefail

snapshot=c317bdb
printf 'snapshot\thistorical_source\tline\treferenced_text\n'
git grep -n -I -E '(NTT-RVV-project|openfhe-install|openfhe-development|gem5-model|\.\./\.\./\.\./ntt/ntt-rvv\.h|\.\./ntt/ntt-rvv\.h)' "$snapshot" -- \
  ':!openfhe-install-purescalar/include/openfhe/cereal/**' \
  ':!openfhe-install-purescalar/include/openfhe/pke/**' |
while IFS= read -r match; do
    # `git grep <tree>` emits tree:path:line:text.  Parse tree first so paths
    # remain useful evidence rather than accidentally becoming the snapshot id.
    rest=${match#*:}
    source=${rest%%:*}
    rest=${rest#*:}
    line=${rest%%:*}
    text=${rest#*:}
    printf '%s\t%s\t%s\t%s\n' "$snapshot" "$source" "$line" "$text"
done
