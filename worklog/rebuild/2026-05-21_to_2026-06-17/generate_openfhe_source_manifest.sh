#!/usr/bin/env bash
# Per-path evidence for the separate OpenFHE repository at its current detached
# HEAD.  Does not alter either repository.
set -euo pipefail

source_root=openfhe-development
snapshot=$(git -C "$source_root" rev-parse HEAD)
printf 'source_snapshot\tmode\tblob\tsize_bytes\tsource_path\tworking_tree_state\n'
git -C "$source_root" ls-tree -r -l "$snapshot" | while IFS=$'\t' read -r meta path; do
    mode=${meta%% *}
    rest=${meta#* }
    rest=${rest#* }
    blob=${rest%% *}
    size=${rest#* }
    full="$source_root/$path"
    if test "$mode" = 160000; then
        # Gitlink: compare the checked-out submodule commit, never hash a
        # directory as if it were a file.
        current=$(git -C "$full" rev-parse HEAD)
        test "$current" = "$blob" && state=SAME_GITLINK || state=CHANGED_GITLINK
    elif test "$mode" = 120000; then
        current=$(readlink -- "$full")
        historical=$(git -C "$source_root" show "$snapshot:$path")
        test "$current" = "$historical" && state=SAME_SYMLINK_TARGET_TEXT || state=CHANGED_SYMLINK_TARGET_TEXT
    elif test "$(git -C "$source_root" hash-object -- "$path")" = "$blob"; then
        state=SAME_CONTENT
    else
        state=CHANGED_CONTENT
    fi
    printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$snapshot" "$mode" "$blob" "$size" "$full" "$state"
done

git -C "$source_root" ls-files --others --exclude-standard | while IFS= read -r path; do
    full="$source_root/$path"
    if test -f "$full"; then size=$(stat -c '%s' -- "$full"); else size=UNKNOWN; fi
    printf '%s\tUNTRACKED\t-\t%s\t%s\tUNKNOWN_DO_NOT_DELETE\n' "$snapshot" "$size" "$full"
done
