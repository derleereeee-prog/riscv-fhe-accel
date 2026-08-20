# Poly MAC 受控实验设计

最后更新：2026-07-13

## 目标

区分 modular multiply/reduction、`acc` load/store、连续 diagonal 间的 dependency，以及 loop/控制开销，而不是把 Ara 总 cycle 直接归因于 reduction。

## 固定条件

- Ara：`2_lanes_512`；
- `N=256`，保持与既有结果一致；
- `q≈50 bit`、同一 `mu` 和 Barrett 参数；
- `reps=1`；
- 初始化、correctness 检查和工具链不变；
- 每个配置保存独立日志，不覆盖 baseline。

## 实验矩阵

### A. 指令链对照

| 配置 | 计算 | 保留内容 | 目的 |
|---|---|---|---|
| raw MAC | `acc += a*b` | 三路 load/store、acc 更新 | 非 modular arithmetic 下界 |
| modular product | `prod = a*b mod q` | Barrett 链，不做 acc 累加 | 估计 reduction 链成本 |
| modular MAC | `acc += prod mod q` | 当前完整实现 | 与既有 baseline 对齐 |
| modular add only | `acc += pre-reduced prod mod q` | acc 流量和 correction | 分离 modular add/acc 成本 |

不同 kernel 的寄存器分配和调度可能变化，因此这些结果用于比较趋势，不作严格 cycle 加法分解。

### B. accumulator locality 对照

| 配置 | diagonal 处理方式 | 目的 |
|---|---|---|
| writeback-per-diagonal | 当前实现，每个 diagonal load/store acc | baseline |
| software-held-acc | 单次 kernel 内循环 diagonal，尽量保持 acc 在 VR | 测试软件重排能否减少往返 |
| fused-local-acc | 后续 RTL 候选模型 | 估计隐藏写回的上限 |

### C. 最小 scale sanity check

只有 A/B 能区分成本来源后，才做 `N=128/256/512` 的线性度检查。已有 `diags=1/4/16` 结果不重复作为主要实验；不直接跑完整大配置。

## 记录指标

每次记录 scalar、RVV software、Ara hardware cycles、correctness、N/diags/reps/q/VLEN/lanes，以及 vector load/store、multiply/high-multiply、shift、compare/subtract 数量。

## 判定规则

- modular product 相对 raw MAC 稳定增加，且改变 accumulator/memory 后仍保持，才支持 reduction 是主要候选；
- held-acc 显著降低 cycle，则 dependency/VRF traffic 不能忽略；
- arithmetic-only 与完整 modular MAC 差距很小，则不优先做 reduction fused instruction；
- 结果矛盾时保留矛盾，扩大参数范围，不强行归纳；
- 结论只适用于当前 Ara、参数和 kernel，不能直接外推完整 EvalRotate。

## 实施顺序

1. 实现并验证 `modular product` 和 `modular add only`；
2. 先跑 `N=256, reps=1` 的最小矩阵；
3. 检查 correctness 和 cycle 输出；
4. 再决定是否实现 held-acc 或进入 RTL 模型；
5. 更新成本拆解、专题索引和必要的总表。

## 当前实施状态

- `FHE_MODE=1`（modular product）和 `FHE_MODE=2`（modular add only）已完成源码编译/链接路径验证；
- 编译使用 `N=256, DIAGS=1, REPS=1`，未启动 Ara 仿真；
- 仓库默认 binary 已重新编译恢复为 `FHE_MODE=0, N=4096, DIAGS=16, REPS=64`；
- 运行前不预写 cycle 结论；结果必须在 Ara correctness 通过后再记录。

## 第一轮结果（N=256, diags=1, reps=1）

| mode | scalar | RVV SW | Ara HW | scalar/HW | correctness |
|---|---:|---:|---:|---:|---|
| modular product | 30,385 | 6,683 | 5,227 | 5.81x | SUCCESS |
| modular add only | 6,605 | 3,560 | 2,405 | 2.75x | SUCCESS |

两项都使用同一 Ara 配置和 q。结果只说明在这个受控配置下，modular product 路径的绝对成本和 RVV 加速空间都高于 modular add-only；不能把 `5,227` 或 `2,405` 直接解释为完整 Poly MAC 中对应阶段的 cycle 占比。
