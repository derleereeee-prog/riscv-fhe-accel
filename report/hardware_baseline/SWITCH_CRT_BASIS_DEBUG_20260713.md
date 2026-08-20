# SwitchCRTBasis direct-port correctness debug

日期：2026-07-13

## 现象

原 direct-port 在 Ara 上表现为：scalar 阶段完成，进入 RVV 路径后没有 `[sw-cycles]`、没有 mismatch 输出，testbench 直接报告 `tohost=8`。

已知失败点：

- `N=128,sizeQ=3,sizeP=2,reps=1`
- `N=512,sizeQ=3,sizeP=2,reps=1`

## 定位实验

| 配置 | workspace | 结果 |
|---|---|---|
| `N=1,sizeQ=1,sizeP=1` | `malloc/free` | `tohost=8`，失败 |
| `N=1,sizeQ=1,sizeP=1` | 静态 workspace | `SUCCESS` |
| `N=128,sizeQ=3,sizeP=2` | 静态 workspace | `SUCCESS` |

`N=128` 静态 workspace 结果：

| 项目 | cycles |
|---|---:|
| scalar | 182409 |
| RVV software window | 22991 |
| RVV hardware window | 22696 |
| speedup | 约 7.96x |

## 根因判断

问题不是当前 V2 modular arithmetic 的 correctness mismatch，而是 Ara bare-metal direct-port 使用动态 `malloc/free` 分配中间 `x` workspace 后，在 RVV 路径中触发异常。

## 修复

`decomp/switch_crt_basis_rvv.c` 增加可配置静态 workspace：

- `FHE_ARA_STATIC_WORKSPACE`
- `FHE_ARA_MAX_N`
- `FHE_ARA_MAX_Q`

`fhe_switch_crt_basis_direct` app 默认启用：

- `FHE_ARA_MAX_N=1024`
- `FHE_ARA_MAX_Q=3`

这样不会改变 gem5/software 侧使用动态 workspace 的实现，只改变 Ara bare-metal direct-port 的 workspace 来源。

## 后续

1. 默认 `N=1024,sizeQ=3,sizeP=2,reps=128` binary 重新编译；
2. 运行完整默认规模，确认 correctness 和 cycle；
3. 若默认规模通过，再将 SwitchCRT 纳入 baseline 总表；
4. 若需要更大 `sizeQ`，扩大静态 workspace 上限时必须同步检查 Ara RAM 容量。

