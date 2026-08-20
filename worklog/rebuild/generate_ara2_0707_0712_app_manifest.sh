#!/usr/bin/env bash
# Freeze the app trees that are directly exercised by 2026-07-07..12 logs.
# Current contents are evidence only; every row is unsafe to move/delete until
# the Ara repository snapshot and log binary identity are closed.
set -euo pipefail

root=external_repos/ara
apps=(
  fhe_auto_2d fhe_auto_precomp fhe_auto_precomp_gem5_like
  fhe_barrett fhe_barrett_gem5_like fhe_copy_layout
  fhe_evaladd_like fhe_evalmult_pt_like fhe_evalrotate_like
  fhe_fastks_inner fhe_matvec_like fhe_modadd_direct fhe_moddown_step
  fhe_ntt_bfly fhe_ntt_full fhe_ntt_kl_pease fhe_poly_mac_direct
  fhe_signed_decomp_direct fhe_switch_crt_basis_direct fhe_tfhe_bootstrap_like
)
printf 'audit_date\tapp\tkind\tsize_bytes\tsha256\tpath\tstatus\n'
for app in "${apps[@]}"; do
    dir="$root/apps/$app"
    test -d "$dir" || { printf '2026-08-17\t%s\tMISSING\t-\t-\t%s\tUNKNOWN_DO_NOT_DELETE\n' "$app" "$dir"; continue; }
    while IFS= read -r -d '' path; do
        if test -L "$path"; then
            kind=symlink; size=$(readlink -- "$path" | wc -c); sha=SYMLINK_TEXT
        else
            kind=file; size=$(stat -c '%s' -- "$path"); sha=$(sha256sum -- "$path" | cut -d' ' -f1)
        fi
        printf '2026-08-17\t%s\t%s\t%s\t%s\t%s\tUNKNOWN_DO_NOT_DELETE\n' "$app" "$kind" "$size" "$sha" "$path"
    done < <(find "$dir" \( -type f -o -type l \) -print0 | sort -z)
done
