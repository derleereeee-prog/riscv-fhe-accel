#!/usr/bin/env bash
set -euo pipefail

root=$(git rev-parse --show-toplevel)
out=${1:-"$root/worklog/analysis/ara2_0707_0712_filesystem_manifest_2026-08-17.tsv"}
mkdir -p "$(dirname "$out")"
exec >"$out"
stage_reports=(
  report/hardware_baseline/REPORT_2026-07_ARA2_BRINGUP_STATUS.md
  report/hardware_baseline/REPORT_2026-07_ARA2_HELLO_WORLD_BASELINE.md
  report/hardware_baseline/REPORT_2026-07_ARA2_DOTPRODUCT_RVV_BASELINE.md
  report/hardware_baseline/REPORT_2026-07_ARA2_EVALROTATE_AND_SMALL_TASKS.md
  report/hardware_baseline/REPORT_2026-07_GEM5_MICROKERNEL_RERUN.md
  report/hardware_baseline/BASELINE_COMPARISON_TABLE.md
  report/hardware_baseline/BASELINE_SPLIT_EXPERIMENTS_20260712.md
  report/hardware_analysis/ARA2_BENCH_SYNTHESIS_AND_EXTENSION_CANDIDATES.md
  report/hardware_analysis/AUTO_PRECOMP.md
  report/hardware_analysis/BARRETT.md
  report/hardware_analysis/COPY_LAYOUT.md
  report/hardware_analysis/EVALADD_LIKE.md
  report/hardware_analysis/EVALMULT_PT_LIKE.md
  report/hardware_analysis/EVALROTATE_LIKE.md
  report/hardware_analysis/FASTKS_INNER.md
  report/hardware_analysis/FULL_NTT_INVALID_ATTEMPT.md
  report/hardware_analysis/GEM5_ARA_GAP_V1.md
  report/hardware_analysis/GEM5_ARA_PARAMETER_GAP_RESEARCH.md
  report/hardware_analysis/GEM5_ARA_SPEEDUP_GAP_INVESTIGATION.md
  report/hardware_analysis/MATVEC_TFHE_WORKLOAD_LIKE.md
  report/hardware_analysis/MODADD_DIRECT.md
  report/hardware_analysis/MODDOWN_STEP.md
  report/hardware_analysis/NTT_BFLY.md
  report/hardware_analysis/NTT_KL_PEASE_ARA_BASELINE.md
  report/hardware_analysis/POLY_MAC_DIRECT.md
  report/hardware_analysis/SIGNED_DECOMP_DIRECT.md
)
method_docs=(hardware_baseline/ARA2_BRINGUP_PLAN.md hardware_baseline/ARA2_CYCLE_COUNTING_METHOD.md hardware_baseline/ARA2_FHE_BASELINE_REPRO.md hardware_baseline/ARA2_GEM5_BASELINE_ALIGNMENT.md hardware_baseline/ARA2_MICROARCH_BASELINE.md hardware_baseline/PRE_EXTENSION_BENCHMARK_BASELINE.md hardware_baseline/PRE_EXTENSION_BENCHMARK_INVENTORY.md hardware_baseline/RVV_DATAFLOW_OPTIMIZATION_CHECKLIST.md)
stage_scripts=(hardware_baseline/scripts/start_ara_batch.sh hardware_baseline/scripts/run_ara_batch_limited.sh hardware_baseline/scripts/run_ara_batch_sequential.sh hardware_baseline/scripts/watch_ara_log.sh)
roots=(results/pre_extension_baseline_2026_07 results/gem5_sensitivity_20260711 results/gem5_sensitivity_20260712)
printf '# Generated 2026-08-17; stage documentation, gem5 result roots, and Ara logs excluding 20260713.\n'
printf 'audit_date\tkind\tsize_bytes\tsha256\tpath\tstatus\n'
emit() { local p=$1 k=$2; [[ -f $root/$p ]] || return 0; printf '2026-08-17\t%s\t%s\t%s\t%s\tUNKNOWN_DO_NOT_DELETE\n' "$k" "$(stat -c %s "$root/$p")" "$(sha256sum "$root/$p" | cut -d' ' -f1)" "$p"; }
for p in "${stage_reports[@]}"; do emit "$p" report; done
for p in "${method_docs[@]}"; do emit "$p" method; done
for p in "${stage_scripts[@]}"; do emit "$p" script; done
for d in "${roots[@]}"; do while IFS= read -r -d '' p; do emit "${p#$root/}" result; done < <(find "$root/$d" -type f -print0 | sort -z); done
while IFS= read -r -d '' d; do name=${d##*/}; [[ $name == *20260713* ]] && continue; while IFS= read -r -d '' p; do emit "${p#$root/}" ara_log; done < <(find "$d" -type f -print0 | sort -z); done < <(find "$root/hardware_baseline/logs" -mindepth 1 -maxdepth 1 -type d -print0 | sort -z)
