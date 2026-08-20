#!/usr/bin/env bash
# Enumerate present filesystem objects related to the first phase but absent
# from the root Git index.  Read-only; output is evidence, never a delete list.
set -euo pipefail

roots=(
  automorph ntt pmul decomp benchmark gem5-model example-ofhe-app gem5-results
  openfhe-install openfhe-install-clang18
  openfhe-install-purescalar openfhe-install-baseline
)

printf 'audit_date\tkind\tsize_bytes\tpath\tstatus\n'
for root in "${roots[@]}"; do
    test -e "$root" || test -L "$root" || continue
    # Use a bulk set difference.  Calling `git ls-files` once per generated
    # object is prohibitively slow for benchmark output directories.
    while IFS= read -r -d '' path; do
        if test -L "$path"; then
            kind=symlink
            size=$(readlink -- "$path" | wc -c)
        elif test -f "$path"; then
            kind=file
            size=$(stat -c '%s' -- "$path")
        else
            continue
        fi
        printf '2026-08-15\t%s\t%s\t%s\tUNKNOWN_DO_NOT_DELETE\n' "$kind" "$size" "$path"
    done < <(comm -z -23 \
        <(find "$root" \( -type f -o -type l \) -printf '%p\0' | sort -z) \
        <(git ls-files -z | sort -z))
done
