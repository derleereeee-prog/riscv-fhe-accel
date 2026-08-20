# Ara app 全量清单

本清单对应 20 个由阶段日志实际引用的 app；逐文件大小与 SHA-256 见 [冻结 manifest](../../analysis/ara2_0707_0712_app_manifest_2026-08-17.tsv)。manifest 共 124 行，当前所有行均为 `UNKNOWN_DO_NOT_DELETE`，因为 Ara 子仓库 dirty 且生成物与源码的历史对应关系尚未闭合。

| 主类 | app 目录 | 角色 | 当前证据状态 |
|---|---|---|---|
| automorphism | `fhe_auto_precomp`, `fhe_auto_precomp_gem5_like` | indexed gather/precompute | VALID_SMOKE_OR_COMPONENT |
| automorphism | `fhe_auto_2d` | 2D exploratory permutation | FAILED_OR_INCOMPLETE |
| arithmetic | `fhe_barrett`, `fhe_barrett_gem5_like` | Barrett modular multiply | VALID_BASELINE |
| NTT | `fhe_ntt_bfly` | butterfly component | VALID_SMOKE_OR_COMPONENT |
| NTT | `fhe_ntt_full` | DIT/GS full attempt | INVALID_ALGORITHM_BASELINE |
| NTT | `fhe_ntt_kl_pease` | software-aligned KL/Pease | VALID_SMOKE_OR_COMPONENT |
| movement | `fhe_copy_layout` | copy/layout | VALID_SMOKE_OR_COMPONENT |
| modular chain | `fhe_moddown_step`, `fhe_modadd_direct` | reduction/add | VALID_SMOKE_OR_COMPONENT |
| decomposition | `fhe_signed_decomp_direct` | shift/mask/scratch | VALID_SMOKE_OR_COMPONENT |
| keyswitch | `fhe_fastks_inner`, `fhe_poly_mac_direct` | inner/FastKS-like MAC | VALID_SMOKE_OR_COMPONENT |
| composite | `fhe_evaladd_like`, `fhe_evalmult_pt_like`, `fhe_evalrotate_like` | workload-like | VALID_SMOKE_OR_COMPONENT |
| composite | `fhe_matvec_like`, `fhe_tfhe_bootstrap_like` | workload-like | VALID_SMOKE_OR_COMPONENT |
| CRT | `fhe_switch_crt_basis_direct` | direct port | FAILED_OR_INCOMPLETE |

每个目录的 `main.c`、`kernel/*.[ch]`、`script/gen_data.py`、`data.S`、`.o` 都是证据对象；`.o`/`data.S` 是生成物，不得在未重建校验前清理。`*_gem5_like` 是变体，不应与主类重复计数。
