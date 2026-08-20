# 执行日志与结果状态

日志文件逐项哈希在 [filesystem manifest](../../analysis/ara2_0707_0712_filesystem_manifest_2026-08-17.tsv)；本表只汇总从 `run_fhe_*.log` 直接读到的结果，避免把 wall-clock、`Executed cycles` 和 `[hw-cycles]` 混为一谈。

全部 60 个非 07-13 `run_fhe_*.log` 的原始字段抽取见 [log result extract](../../analysis/ara2_0707_0712_log_result_extract_2026-08-17.tsv)；其中 33 个含完整三种 counter，27 个没有完整 counter，后者不能补算成性能结果。

| app/族 | 直接证据 | 结果/状态 | 可用范围 |
|---|---|---|---|
| `fhe_barrett*` | `ara_small_20260709_213648`、`ara_20260709_101809` | scalar 588915/588006，hw 83457/83459；成功 | VALID_BASELINE，约 7.05x |
| `fhe_ntt_bfly` | `ara_small_20260709_213648` | scalar 256339，hw 83467；成功 | butterfly component，约 3.07x |
| `fhe_auto_precomp*` | `ara_small_20260709_213648` | scalar 100455/99836，hw 26635/26630；成功 | gather component，约 3.76x |
| `fhe_auto_2d` | `ara_small_20260709_213648` | `tohost=9223372036854775807`，rc=255 | FAILED_OR_INCOMPLETE |
| `fhe_copy_layout` | `ara_small_20260709_213648` | scalar 319835，hw 104539；成功 | smoke，约 3.06x |
| `fhe_modadd_direct` | `ara_small_light_20260709_224718` | scalar 381490，hw 72206；成功 | smoke，约 5.28x |
| `fhe_moddown_step` | `ara_small_20260709_213648` | scalar 1497733，hw 753307；成功 | reduction component，约 1.99x |
| `fhe_signed_decomp_direct` | `ara_small_light2_20260709_231337` | scalar 1830980，hw 1243144；成功 | smoke，约 1.47x |
| `fhe_fastks_inner` | `ara_small_smoke_20260709_235136` | scalar 34419，hw 5561；成功；另一轮 DPI crash | smoke only，约 6.05x |
| `fhe_poly_mac_direct` | `ara_small_smoke_20260709_235136` | scalar 487063，hw 99053；成功；main 轮 DPI crash | component only，约 4.86x |
| `fhe_evaladd_like` | small + sequential logs | 两组均成功；规模不同 | 不合并为单一周期结论 |
| `fhe_evalmult_pt_like` | small + sequential logs | 两组均成功；规模不同 | 不合并为单一周期结论 |
| `fhe_evalrotate_like` | `ara_evalrotate_fix`、`n4096`、heavy3 | fix/n4096 成功；heavy3 DPI crash | like workload；约 1.81x 只按对应规模引用 |
| `fhe_matvec_like` | `ara_missing_20260710_153847` | light scalar 725391，hw 152784；重跑不完整 | light smoke，非 OpenFHE 端到端 |
| `fhe_tfhe_bootstrap_like` | heavy3 + small logs | heavy3/small 均有成功窗口 | composite smoke |
| `fhe_ntt_full` | `ara_ntt_full*` | 部分 smoke 成功，但算法为 DIT/GS | INVALID_ALGORITHM_BASELINE |
| `fhe_ntt_kl_pease` | `ara_ntt_kl_pease_*` | N=64/256 forward/inverse 成功 | same-algorithm smoke，非最终大 N |
| `fhe_switch_crt_basis_direct` | `ara_small_smoke_20260709_235136` | `tohost=8`，无有效 RVV window | FAILED_OR_INCOMPLETE |

失败、超时、DPI assertion 和成功日志必须一起归档：失败日志说明测试边界，不能删除后只留下漂亮的 speedup。
