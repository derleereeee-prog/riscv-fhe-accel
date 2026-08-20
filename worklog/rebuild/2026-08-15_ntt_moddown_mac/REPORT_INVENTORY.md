# 08-15 报告与证据清单

已逐份读取并交叉核对的核心报告：

|主题|报告|对应产物|状态|
|---|---|---|---|
|NTT final|`ara_ntt_final_closeout/README.md`, `AUDIT.md`|`runs/n4096/` 全候选、verify/collect 脚本|H4/BEST 完成|
|NTT ILP|`archives/phase/2026-08-15/ntt_ilp/RESULTS.md`|P0/U2/I2/U4/I4 logs、stage/observer CSV|I4 保留|
|NTT dependency|`archives/phase/2026-08-15/ntt_dependency/FINAL_REPORT.md`, `observer/ARCHIVE.md`|K0/H4 logs、edge/identity CSV、observer RTL|主要 RAW；Ara delivery 1–2 cycles；部分边界 unresolved|
|ModDown A1|`ara_moddown_ae_branchless_v1/README.md`, `RESULTS.md`|B0/A1 ELF、dump、3× logs、edge host test、源码|A1 保留|
|ModDown A2|`ara_moddown_full_branchless_v2/README.md`, `RESULTS.md`|A1/A2 ELF、dump、3× logs、源码|A2 最佳|
|MAC M1|`ara_modular_mac_full_branchless_v1/README.md`, `RESULTS.md`|M0/M1 ELF、dump、3× logs、源码|M1 保留|

报告中的数值均能在原始日志的 `[rvv-forward-cycles]` 或 `[hw-cycles]`、CSV、反汇编和源码快照之间找到对应关系。build.log、host edge log 和 observer-only log 被单独标注，未混入 full-kernel 周期。
