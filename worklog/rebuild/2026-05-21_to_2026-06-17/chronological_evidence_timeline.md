# 第一阶段时间线：按文档日期，而非事后目录名

Git 在此区间只有 2026-05-21 初始/automorph 提交和 2026-06-17 聚合快照 `c317bdb`；它不能逐日证明 05-25～06-09 的编辑时刻。本时间线以报告正文日期、原始输出文件名和 Git blob 为证据，并把“报告声称”与“本次复跑”分开。

|时间|直接证据|已做工作/实现|结果状态|
|---|---|---|---|
|05-21|`automorph/results/bench_20260521_221222.txt`、`layer1-test.md`、commit `decd19e/e9995d6/9443029`|Automorph scalar、naive、2D indexed implementation；规避 gem5 page-size stride/`vid.v` 问题|standalone 原始输出保留；不等同 OpenFHE 端到端|
|05-25|`REPORT_2026-05-25.md`|EvalRotate 调用链；NTT、Barrett、Automorph precomp、SwitchCRT 等接入规划/实现|早期 speedup 已被 06-06 基线修正取代|
|05-28|`REPORT_2026-05-28.md`|Automorph 从 naive 切到 `PrecomputeAutoMap` gather；修正声明/override 链接；CKKS 操作测试|早期 scalar NTT 污染，性能表仅保留为过程证据|
|05-30|`REPORT_2026-05-30.md`、PMUL sources|定位 `ModMul`/`ModMulEq` 注入错位，调整 Barrett；继续 profile/TFHE 组件|性能受后续 baseline/版本修正约束|
|06-02～06-04|`SIGNED_DECOMP_RVV.md`、`REPORT_2026-06-04.md`、benchmark/decomp sources|Signed decomposition、TFHE/CKKS 汇报、MatVec/BlindRotate 输入生成与 load-only 测量链|06-04 数字明确失效；方法/源/数据继续保留|
|06-06|`REPORT_2026-06-06_BASELINE_FIX.md`、`REPORT_2026-06-06_THREE_BASELINE.md`|定位 NTT scalar 注入污染；建立 `rv64gc` pure scalar、干净 `rv64gcv` auto-vector、手写控制三口径|第一阶段结果解释的主边界；实际复跑未在本次整理执行|
|06-09|`REPORT_2026-06-09_JUSTIFY_SPEEDUP.md`|将三口径与反汇编论证整理为 speedup justification|是方法论/汇报证据，不新造实验|
|06-17|Git commit `c317bdb`|将上述代码、报告、数据、模型配置聚合为 504 个受控文件快照|本审计的历史对象边界；不是当前树的全部资产|

## 归档状态

这一时间线不授权把任何源码移入“05-21”或“06-06”目录：同一文件在阶段中可能多次改动，且当前存在后续修改。时间归档当前只允许在 `worklog/rebuild/` 保存 manifest、blob 与源路径映射；实施物仍原位 `KEEP_IN_PLACE` 或 `UNKNOWN_DO_NOT_DELETE`。

