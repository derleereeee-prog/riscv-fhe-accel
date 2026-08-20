# 去向矩阵

|对象|处理|去向|状态|
|---|---|---|---|
|NTT closeout/ILP/dependency 报告与脚本|不移动，加入总索引|各自 `research/ara_ntt_*`|已核对|
|ModDown A1/A2 报告、源码、ELF/dump、日志|不移动，A2 标为最佳|各自 `research/ara_moddown_*`|已核对|
|MAC M0/M1 报告、源码、ELF/dump、日志|不移动，M1 标为最佳|`research/ara_modular_mac_full_branchless_v1`|已核对|
|CSV、observer、SHA256SUMS、build/host 日志|保留原位|对应 `runs/`, `observer/`, 根目录|UNKNOWN_DO_NOT_DELETE（按证据类型使用）|
|当前/历史 worktree 依赖|不复制、不删除|`.worktrees/ara-roofline-v2-baseline`（报告引用）|UNKNOWN_DO_NOT_DELETE|
