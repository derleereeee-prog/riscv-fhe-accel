# Baseline Scale / Dataflow Split Experiments

> 阶段审计注记（2026-08-17）：本文主体对应 2026-07-12，但第 3 节 Poly-MAC diagnostics 和第 4 节 ModDown sizeQ 扫描明确标注为 2026-07-13，不能纳入 07-07—12 阶段结论；它们只作为后续阶段交叉引用。

日期：2026-07-12

这份记录只保存为维护总表服务的追加实验，不替代单项 benchmark 分析报告。

## 本轮目的

验证两个扩展候选是否能通过规模或数据流拆分得到更清晰的结论：

1. `poly_mac_direct`：区分规模增长和 modular MAC 本身的成本；
2. `moddown_step`：区分 tower/元素规模和 modular chain 的成本。

## 实验结果

| ID | App | 编译参数 | Ara 配置 | 结果 | 解释 |
|---|---|---|---|---|---|
| S1 | `fhe_poly_mac_direct` | `FHE_N=1024, FHE_DIAGS=16, FHE_REPS=1` | `2_lanes_512` | 本次人为 180 s 上限后停止 | 程序成功编译，但仿真未产生完整 cycle 结果；不能据此判断该规模不可运行 |
| S2 | `fhe_moddown_step` | `FHE_N=1024, FHE_SIZEQ=3` | `2_lanes_512` | 本次人为 120 s 上限后停止 | 程序成功编译，但仿真未产生完整 cycle 结果；不能据此判断该规模不可运行 |

## 现有可用锚点

| App | 参数 | Ara scalar | Ara RVV SW | Ara RVV HW | 状态 |
|---|---|---:|---:|---:|---|
| `fhe_poly_mac_direct` | `N=256, diags=16, reps=1` | 487063 | 100247 | 99053 | 成功，约 4.89x |
| `fhe_moddown_step` | `N=4096, sizeQ=7` | 1497733 | 753665 | 753307 | 成功，约 1.99x |

这两个锚点参数不同，不能直接用于规模拟合，只用于 sanity check。

## Poly MAC diags 扫描结果（2026-07-13）

固定 `N=256, q≈50b, reps=1`，三个 binary 并行运行，均通过 correctness：

| diags | scalar cycles | RVV SW cycles | RVV HW cycles | scalar/RVV SW | scalar/RVV HW | 结果 |
|---:|---:|---:|---:|---:|---:|---|
| 1 | 32596 | 7581 | 6147 | 4.30x | 5.30x | SUCCESS |
| 4 | 123453 | 25896 | 24730 | 4.77x | 4.99x | SUCCESS |
| 16 | 487063 | 100247 | 99053 | 4.86x | 4.92x | SUCCESS |

日志：`hardware_baseline/logs/poly_mac_diags_parallel_20260713_193610/`

### 定位结论

- 没有发现 `diags=1/4/16` 的 correctness failure；三个点都输出 `SUCCESS`。
- RVV HW cycles 基本按 diagonal 数量线性增长：约 6.2k cycles/diagonal。
- `diags=16` 的低 speedup 不是异常，而是 modular MAC 主循环随 diagonal 数量增长后的正常结果。
- 当前数据支持：Poly MAC 的主要成本在每个 diagonal 的 modular multiply/reduction dataflow，而不是固定启动开销或某个特殊 diagonal。

## ModDown sizeQ 扫描结果（2026-07-13）

固定 `N=256`，改变 `sizeQ=1/3/7`，三个 binary 均通过 correctness：

| sizeQ | scalar cycles | RVV SW cycles | RVV HW cycles | scalar/RVV HW | 结果 |
|---:|---:|---:|---:|---:|---|
| 1 | 13433 | 7105 | 6731 | 2.00x | SUCCESS |
| 3 | 40141 | 20747 | 20389 | 1.97x | SUCCESS |
| 7 | 94133 | 48056 | 47705 | 1.97x | SUCCESS |

日志：`hardware_baseline/logs/ntt_fix_moddown_20260713_194527/`

结论：ModDown cycles 基本随 input tower 数量线性增长，RVV speedup 稳定在约 2x；没有发现某个 `sizeQ` 的 correctness 或结构性异常。

## 修正后的后续方法

本轮没有得到足够长时间的完整结果，因此不能据此判断大规模 Ara Verilator workload 不可扩展。后续大任务按研究需要运行，不设置人为 timeout；通过日志、阶段性输出和后台进程状态观察进度。

规模/数据流拆分用于解释大任务，不替代大任务本身。

### Poly MAC

- 固定 `N=256`，改变 `FHE_DIAGS=1/4/16`，观察每增加一个 diagonal 的成本；
- 固定 `N=256, diags=1`，比较 raw MAC 与 modular MAC；
- 单 diagonal 趋势用于解释大任务；大规模任务仍按计划运行。

### ModDown

- 固定 `N=256`，改变 `FHE_SIZEQ=1/3/7`，观察 tower 规模影响；
- 固定 `sizeQ=1`，比较 subtract-only、modular multiply/reduction、完整 chain；
- 为 arithmetic-only 和 movement-only 增加轻量入口，同时保留并继续运行完整 app。

## 工程动作

- `fhe_poly_mac_direct/main.c` 已支持 `FHE_N`、`FHE_DIAGS`、`FHE_REPS` 编译宏；
- `fhe_moddown_step/main.c` 已支持 `FHE_N`、`FHE_SIZEQ` 编译宏；
- 下一轮可并行推进轻量 dataflow split 和大规模 Ara 任务；大任务不设置 timeout。
