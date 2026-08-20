# G2 Barrett Tail 任务计划

最后更新：2026-07-23  
状态：G2 语义、scalar correctness oracle、Ara 插入点审计、Prototype A arithmetic module、Ara custom0 smoke 和可变 q-state smoke 已完成；进入单 tower N=256 workload 关卡

## 1. 目标

验证 G2 是否是一个真正小面积、可复用、值得实现的 RVV lane-local reduction 扩展：

```text
lo_ab - qest*q → correction × 2
```

## 2. 阶段计划

### 阶段 0：范围和 baseline 冻结

- 固定 Ara `2_lanes_512` 和项目自定义编译流程；
- 固定 FastKS held-full 与 ModDown baseline；
- 明确不做 G3、hidden accumulator 和完整 OpenFHE；
- 建立本目录索引和决策门。

产出：`README.md`、`BASELINE.md`、`DECISION_GATES.md`、`INDEX.md`。

2026-07-23：完成 `G2_SEMANTICS.md`、`SOFTWARE_REFERENCE.md` 和 `software/` reference harness。6 个 50/51/60-bit synthetic/real modulus 各 100,000 个 deterministic random pairs，加边界样例，全部 PASS。确认 `n7>=64` 的 60-bit 路径使用 `hi2 >> (n7-64)`，没有未定义的 64-bit shift。

### 阶段 1：G2 语义和软件 reference

- 定义 `vbarrett.cfg` 的 q-state；
- 定义 `vbarrett.tail vd,vs1,vs2,vm`；
- 明确 mask、tail、vl、vtype、异常和 ordering；
- 对 50/51/60-bit modulus 建立 scalar oracle；
- 以现有 Barrett intermediate 生成 `lo_ab/qest`，验证 G2 输出。

停止条件：语义无法在 FastKS/ModDown 之间统一，或 60-bit 需要固定硬编码。

### 阶段 2：Ara 插入点审计

- 定位 Ara multiplier、VALU、mask、VRF writeback 和 sequencer；
- 确认 G2 是否可复用现有 `vmul`/VALU datapath；
- 估算 q-state、控制、旁路和 pipeline stall 成本；
- 检查 vector×vector 与 vector×scalar 是否需要两套 datapath；
- 审计 custom encoding 和 context-save 语义。

停止条件：需要独立大面积 modular multiplier、复杂新状态或无法复用 FastKS/ModDown。

2026-07-23：审计完成。确认 MFPU EW64 SIMD multiplier、MFPU result queue、mask 和 VRF writeback 可复用；G2 仍需 decoder、operation routing、MFPU post-multiply tail、valid/ready/latency 和 clock-gating 修改。`q/mu/shift` 的隐式 architectural state 尚未冻结，不能把它当作“只增加几个寄存器”。另确认项目已有 `custom0` 软件 encoding 常量，但 Ara dispatcher 尚未处理该 opcode。详见 `ARA_INSERTION_POINT_AUDIT.md` 和 `ENCODING_AND_PARAM_INJECTION.md`。

### 阶段 3：最小 RTL prototype

- 先实现 Prototype A：参数显式进入测试 datapath，只验证 multiplier 后的 tail correction；
- 复用 MFPU multiplier、result queue、mask 和 VRF writeback；
- 在 Prototype A correctness 通过后，才实现 Prototype B 的 `q_state + tail correction`；
- 保留标准 RVV `vl/vtype/vm/tail` 行为；
- 建立 unit-level lane arithmetic testbench；
- 建立 Ara bare-metal smoke app。

2026-07-23：`rtl/g2_tail.sv` 和独立 Verilator testbench 完成；invalid path、代表性 50/51/60-bit 边界及 10,000 个 deterministic cases 全部 PASS。随后完成 Ara `ara_pkg.sv`/dispatcher/MFPU 接入；custom0 单指令 full-system smoke 已通过，测得 `[hw-cycles]: 2450`。

### 阶段 4：正确性和周期

按顺序执行：

1. scalar reference；
2. host/vector functional reference；
3. 50/51/60-bit boundary/random correctness；
4. FastKS `N=256`；
5. ModDown `N=256,sizeQ=1/3/7`；
6. Ara HW cycle 对照。

大任务不设置人为 timeout；在小规模 correctness 和插入点关卡通过前不启动大规模仿真。

当前进入阶段 4 前置关卡：先把 Prototype A 的 q/operand 约定、valid/ready、EW64、mask/tail 限制写成明确的实验接口，再接入 N=256 FastKS/ModDown 诊断；2450 cycles 仅是 8-lane smoke 的指令级记录，不能外推为 workload speedup。

2026-07-23：完成 `N256_WORKLOAD_EXPERIMENT_PLAN.md`。确认当前固定 q Prototype A 不能直接覆盖真实多 tower workload；下一步先冻结 q-state/显式第三输入的实验接口，再做单 tower N=256，之后才做 FastKS/ModDown 最小成对矩阵。

2026-07-23：完成 `Q_STATE_INTERFACE_AUDIT.md`。确认当前两源 custom0 encoding 无法无歧义地携带 `qest + lo_ab + q` 三个独立输入；推荐先实现每 tower 一次的 `vbarrett.cfg` q-state，再做真实 N=256 workload。

2026-07-23：完成 q-state Prototype B smoke。新增 `VBARRETT_CFG`，并用不同于 reset fallback 的 q 完成 Ara full-system correctness PASS；记录 `[hw-cycles]: 2878`。固定 q smoke 为 2450 cycles，当前 config prototype 的额外开销约 428 cycles，仅作接口证据，尚不作 workload 结论。

### 阶段 5：area/timing/Amdahl 决策

- 统计新增寄存器、乘法/减法/比较/旁路逻辑；
- 检查关键路径和时序变化；
- 计算 FastKS、ModDown 和 profile-level 上界；
- 与 held-full、普通 RVV scheduling、G3 上界比较；
- 决定保留 G2、扩大 G3，或停止 Poly MAC RTL 方向。

## 3. 当前不做

- 不重跑已经完成的 held-acc、diags=1/4/16、N=4096 direct kernel；
- 不把 gem5 held-acc 的 `3.82x` 当作 G2 收益；
- 不将 G2 opcode 直接当成最终 ISA；
- 不在面积/时序未审计前宣称“小面积”；
- 不把 G2 的 direct-kernel cycle reduction 等价为完整 EvalRotate 加速。

## 4. 完成标准

任务只有在以下内容齐全后才结束：

- G2 语义和 50/51/60-bit correctness；
- Ara 插入点和状态成本审计；
- 最小 RTL prototype 或明确证明不可行；
- FastKS/ModDown cycle 对照；
- area/timing/Amdahl 分析；
- 与现有 RVV、G3 和相关工作的差异结论。
