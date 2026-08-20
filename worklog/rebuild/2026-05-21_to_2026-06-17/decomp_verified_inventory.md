# 逐文件重审：Decomp / SwitchCRT / Keyswitch（2026-05-21～06-17）

> 状态：`IN_PROGRESS_NOT_A_STAGE_CONCLUSION`。历史快照 `c317bdb`，树 `decomp=bbe5d2233c91216f7e5f2790788bc2b4a26ebb3d`，共 **12** 文件、**54,411 B**。

## 1. 逐文件清单

| 路径 | blob | B | 已核对作用 | 当前状态 | 处置 |
|---|---|---:|---|---|---|
| `DECOMP_TASK.md` | `f5052b80` | 4,881 | SwitchCRT 目标/注入设计，结果栏原为待填 | HEAD 未变 | 保留，历史计划 |
| `Makefile` | `a2c66f9d` | 1,370 | 构建 switch/override/signed-decomp objects | HEAD 未变 | 保留，历史构建入口 |
| `SIGNED_DECOMP_RVV.md` | `42d24386` | 6,476 | SignedDigitDecompose 算法、注入和测量 | HEAD 未变 | 保留，性能须受基线修正约束 |
| `SWITCH_CRT_BASIS_RVV.md` | `0f4d3ed2` | 5,433 | ApproxSwitchCRTBasis V1/V2、溢出范围、注入 | HEAD 未变 | 保留，主实现说明 |
| `dcrtpoly_approx_switch_rvv_override.cpp` | `68fdbc9d` | 1,076 | DCRTPoly ApproxSwitchCRT 显式实例化/override | HEAD 未变 | 保留，注入关键源码 |
| `keyswitch_prof_override.cpp` | `3e29a416` | 8,617 | 三个 KeySwitchHYBRID 函数的 profile override | HEAD/工作树已改 | `UNKNOWN_DO_NOT_DELETE` |
| `lwe_keyswitch_rvv_override.cpp` | `ad1ad111` | 3,370 | LWE keyswitch ModSub RVV override/self-check | HEAD 未变 | 保留；尚不能代替 TFHE end-to-end 结论 |
| `signed_decomp_rvv.c/.h` | `ab382bc1` / `f734ef1c` | 5,905 / 1,034 | 两路 signed gadget decomposition RVV kernel/API | HEAD 未变 | 保留，活跃历史实现 |
| `signed_decomp_rvv_override.cpp` | `cafb5a35` | 2,366 | `RingGSWAccumulator::SignedDigitDecompose` 链接 override | HEAD 未变 | 保留，注入关键源码 |
| `switch_crt_basis_rvv.c/.h` | `84889595` / `12a4e416` | 12,334 / 1,549 | V2 split/deferred-carry ApproxSwitchCRT kernel/API | HEAD/工作树已改 | `UNKNOWN_DO_NOT_DELETE` |

## 2. 已验证实现关系

- ApproxSwitchCRT 不依赖普通重新编译 benchmark 的模板实例化；历史方案是 `dcrtpoly_approx_switch_rvv_override.cpp` 的 COMDAT WEAK 显式实例化，且链接位置在 archive group 前。该约束须随源码保存。
- SignedDigitDecompose 经 `signed_decomp_rvv_override.cpp` 覆盖 `RingGSWAccumulator` 方法；文档记录 N=1024 correctness OK 及 9.11x 历史结果。
- `keyswitch_prof_override.cpp` 不是计算优化本体，而是为 `EvalKeySwitchPrecomputeCore`、`EvalFastKeySwitchCoreExt`、`EvalFastKeySwitchCore` 建 profile 边界；它解释后续“Other/拷贝”结论，不能删除。
- 当前未跟踪 `dcrtpoly_approx_moddown_prof_override.cpp` 不属于 c317bdb；不得并入本阶段或删除。

## 3. 结论状态与限制

早期 EvalRotate/TFHE 端到端数字包含污染的 scalar NTT 分母，需使用 06-06 修正报告。可保留的事实是：NTT 污染范围仅 NTT，SwitchCRT/SignedDecomp/Barrett 实现和正确性材料仍需保留；但任何端到端加速比必须标为 `HISTORICAL_SUPERSEDED_PERFORMANCE`，直到在冻结历史 worktree 中复验。

## 4. 生成物与迁移决定

`decomp/bin/` 及 profile object 是当前生成物，不在历史 tree；没有建立 source/blob/toolchain/output 映射，全部 `UNKNOWN_DO_NOT_DELETE`。活跃 `decomp/` 不移动；时间归档仅建立历史 tree/blob 与文档/结果引用。
