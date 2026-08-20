# G2 Barrett Tail 子任务索引

最后更新：2026-07-23

当前状态：G2 语义、scalar correctness oracle、Ara 插入点审计、Prototype A arithmetic module、Ara custom0/MFPU 接入和可变 q-state smoke 已完成；下一步是单 tower N=256 FastKS/ModDown 语义与周期关卡。

| 文件 | 状态 | 内容 |
|---|---|---|
| [README.md](README.md) | 已建立 | 任务边界、baseline 和目录说明 |
| [SCHEDULE.md](SCHEDULE.md) | 已建立 | 阶段计划和停止条件 |
| [BASELINE.md](BASELINE.md) | 已建立 | FastKS/ModDown 固定 baseline |
| [DECISION_GATES.md](DECISION_GATES.md) | 已建立 | 语义、硬件、周期、面积和 workload 决策关卡 |
| [G2_SEMANTICS.md](G2_SEMANTICS.md) | 已完成 | G2 指令语义和 correctness 边界 |
| [SOFTWARE_REFERENCE.md](SOFTWARE_REFERENCE.md) | 已完成 | scalar G2 reference、测试矩阵和运行结果 |
| [ARA_INSERTION_POINT_AUDIT.md](ARA_INSERTION_POINT_AUDIT.md) | 已完成 | Ara RTL 插入点、可复用路径和 q-state 成本 |
| [RTL_PROTOTYPE_PLAN.md](RTL_PROTOTYPE_PLAN.md) | 已完成 | Prototype A/B 的最小 RTL 修改方案 |
| [ENCODING_AND_PARAM_INJECTION.md](ENCODING_AND_PARAM_INJECTION.md) | 已完成 | custom0 可用性、prototype encoding 和参数注入边界 |
| [N256_WORKLOAD_EXPERIMENT_PLAN.md](N256_WORKLOAD_EXPERIMENT_PLAN.md) | 已完成 | q-state 关卡、单 tower bring-up 和 FastKS/ModDown N=256 成对矩阵 |
| [Q_STATE_INTERFACE_AUDIT.md](Q_STATE_INTERFACE_AUDIT.md) | 已完成 | 固定 q 原型边界、第三 vector 输入限制和 q-state 推荐接口 |
| [RTL_CHANGELOG.md](RTL_CHANGELOG.md) | 进行中 | Prototype A 实际 RTL 修改、custom0 debug 和 full-system smoke 记录 |
| `CYCLE_AREA_EVALUATION.md` | 待完成 | cycle/area/timing/Amdahl 结果 |

## 当前 correctness 结果

`software/test_g2_reference.c` 使用 scalar `__uint128_t` oracle，对 6 个 50/51/60-bit synthetic/real modulus 各执行 100,000 个 deterministic random pairs，并覆盖 `0/1/2/q-2/q-1` 边界，全部 PASS。

`rtl/g2_tail.sv` 的独立 Verilator testbench 已通过：代表性 50/51/60-bit 边界及 10,000 个 deterministic cases，全部 PASS。固定 q custom0 smoke PASS；随后用不同 q 完成 `VBARRETT_CFG` → `VBARRETT_TAIL` full-system correctness PASS，`[hw-cycles]: 2878`。该结果证明 q-state prototype 可工作，但不代表最终 ISA 或 workload speedup。
