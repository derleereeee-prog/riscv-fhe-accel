#!/usr/bin/env bash
# Emit the immutable, per-path evidence manifest for the 2026-06-17 snapshot.
# No file is moved or deleted by this script.  Run from repository root:
#   bash worklog/rebuild/2026-05-21_to_2026-06-17/generate_c317bdb_manifest.sh > /tmp/c317bdb-manifest.tsv
set -euo pipefail

snapshot=c317bdb
printf 'snapshot\tmode\tblob\tsize_bytes\thistorical_path\tcurrent_path_state\n'
git ls-tree -r -l "$snapshot" | while IFS=$'\t' read -r meta path; do
    mode=${meta%% *}
    rest=${meta#* }
    type=${rest%% *}
    rest=${rest#* }
    blob=${rest%% *}
    size=${rest#* }
    if test -e "$path" || test -L "$path"; then
        # A symlink is compared as link text: do not dereference it.
        if test "$mode" = 120000; then
            current=$(readlink -- "$path")
            historical=$(git show "$snapshot:$path")
            if test "$current" = "$historical"; then state=SAME_SYMLINK_TARGET_TEXT; else state=CHANGED_SYMLINK_TARGET_TEXT; fi
        elif test "$(git hash-object -- "$path")" = "$blob"; then
            state=SAME_CONTENT
        else
            state=CHANGED_CONTENT
        fi
    else
        state=MISSING_FROM_CURRENT_TREE
    fi
    printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$snapshot" "$mode" "$blob" "$size" "$path" "$state"
done
