# 源码、命令和产物绑定

|链|源码/脚本|历史构建证据|需保留的边界|
|---|---|---|---|
|NTT ILP|`ara_ntt_cross_butterfly_ilp/run_staircase.sh`、`summarize.py`|`fhe_ntt_openfhe_n1024`, `config=2_lanes_512`, C1/C2/C3 与 `NTT_CROSS_BF_MODE=1..4`|P0 是复制的 08-14 S3 frozen ELF；不把当前源码当作当时源码|
|NTT closeout|`ara_ntt_final_closeout/scripts/run_all.sh`, `collect_results.py`, `verify_closeout.py`|`fhe_ntt_openfhe_n4096`, H4 masks、N=4096 q/root/tables、H4 ELF SHA provenance|当前 H4 重建声称已由 AUDIT 证明；其余 observer ELF 是独立窗口|
|ModDown A1/A2|研究目录 `source/moddown_step_a*.c`、build.log|detached `.worktrees/ara-roofline-v2-baseline/apps`，clang RVV、`FHE_N=256`, `FHE_SIZEQ=7`, `NR_LANES=2`, `VLEN=512`|历史 worktree/RTL 状态不能从当前 mtime 推断|
|MAC M0/M1|`source/poly_mac_rvv_m0.c`, `poly_mac_rvv_m1.c`|detached apps，`FHE_N=256`, `FHE_DIAGS=4`, `FHE_REPS=1`, `FHE_MODE=0`, `ROOFLINE_V2_MEASURE=1`|日志无 FU accept counter；动态计数只作静态/迭代闭合|

所有 ELF、dump、build.log、run.log、CSV 和 SHA256SUMS 均已进入 manifest；没有复制源码、没有覆盖 baseline，也没有删除生成物。
