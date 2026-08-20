# G2 N=256 workload 实验计划

最后更新：2026-07-23

## 目的

把已经通过 full-system smoke 的 Prototype A，从“固定 q 的单指令证明”推进到真实
FastKS/ModDown 形态的 N=256 小规模关卡。该阶段只回答两个问题：

1. G2 的输入/输出语义能否嵌入现有真实 Barrett 数据流；
2. 在不改变 loop/dataflow 的前提下，G2 是否真的减少动态指令和 Ara cycles。

不在本阶段宣称完整 EvalRotate 加速，也不启动 N=4096 大任务。

## 现有 Prototype A 的边界

当前 custom0 指令为：

```text
custom0 vd=rd, vs1=rs1, vs2=rs2
vs1 = qest, vs2 = lo_ab, q = MFPU parameter
```

它已经证明 decoder → dispatcher → MFPU → VRF writeback 正确，但 q 固定在硬件参数中，
不能覆盖 FastKS/ModDown 的多 tower q。当前 `2450` cycles 只作为 smoke 记录，不能
作为 workload baseline 或 speedup。

## 冻结的实验变量

### FastKS

| 变量 | 固定值 |
|---|---:|
| Ara | `2_lanes_512` |
| N | 256 |
| digits | 3 |
| output towers | 10 |
| accumulator | 两路 |
| loop/dataflow | 与 held-full 完全相同 |
| q/mu/shift | 使用每个 tower 的真实 metadata |

### ModDown

| 变量 | 固定值 |
|---|---:|
| Ara | `2_lanes_512` |
| N | 256 |
| sizeQ | 1、3、7 |
| 前处理 | 保持现有 diff/borrow 不变 |
| q/pinv/mu | 使用现有 kernel 的 tower metadata |

## 实施顺序

### Gate A：q-state 方案冻结

比较两个候选接口：

1. `vbarrett.cfg`：由标量寄存器写入 q-state，后续 tail 指令隐式读取；
2. 显式第三输入：把 q 作为 vector operand 传入，仅用于实验，不作为最终 ISA。

选择标准是：FastKS 与 ModDown 共用、每 tower 切换一次、不会把 q 的重复 load 放回
每个 coefficient 的关键路径。若 q-state 的 context-save、ordering 或 CSR 语义没有
明确答案，停止 workload 接入，不伪造 speedup。

### Gate B：单 tower真实数据流

先固定一个 50/51/60-bit tower，构造 N=256 kernel：

- 保持现有 held-full 的输入、metadata、accumulator 和计时边界；
- 仅将 `qest*q → remainder → correction` 替换为 G2；
- scalar reference、原 RVV kernel、G2 kernel 三者逐元素比较；
- 记录动态指令、HW cycles、cycles/coefficient 和 q bit-width。

单 tower 通过后，再做 Q/P 各一个 tower，确认 q-state 切换和 evaluation-key index
映射没有被隐藏。

### Gate C：真实 N=256 成对矩阵

只运行以下最小矩阵：

| workload | baseline | G2 | correctness |
|---|---|---|---|
| FastKS held-full | 原 RVV held | G2 held | 必须 PASS |
| ModDown | 原 RVV | G2 | 必须 PASS |
| ModDown sizeQ=1/3/7 | 原 RVV | G2 | 必须 PASS |

每个 case 报告：kernel cycles、cycles/coefficient、动态 tail 指令数、q-state 切换
次数、与原 RVV 的相对变化。不得把 smoke cycles 与这些结果相加或直接比较。

### Gate D：归因和停止

- 若 G2 指令执行但 cycles 不下降，检查是否被 multiplier/VRF/访存并行隐藏；
- 若只减少静态 instruction count，不能直接称为硬件收益；
- 若 FastKS 与 ModDown 均有稳定净收益，再进入 area/timing；
- 若 q-state 成本抵消 tail 收益，停止 G2 workload 扩展，保留 smoke 和 correctness 结果。

## 当前下一动作

先实现并验证 q-state 的最小实验接口，不改 FastKS/ModDown 主 kernel。接口通过后，
从一个真实 tower 的 N=256 成对 case 开始；不直接运行多 tower大任务。
