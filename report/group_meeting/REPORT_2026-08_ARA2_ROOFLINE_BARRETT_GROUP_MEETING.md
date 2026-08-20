# 组会汇报：从 Roofline 到 Barrett RTL 优化

## 汇报形式

共 6 页 PPT，讲稿承担主要解释，页面只保留关键图、关键数据和结论。

汇报主线：

```text
三层 Roofline
    ↓
Barrett 微架构分解
    ↓
Candidate S 优化
    ↓
端到端 cycle closure
```

## Slide 1：Physical AXI Roofline

### 页面内容

标题：`Physical AXI Roofline`

| Ceiling | Bandwidth |
|---|---:|
| Unit-stride load | 7.053 B/cycle |
| Unit-stride store | 7.947 B/cycle |
| Unit-stride copy | 3.657 B/cycle |
| Generic indexed load | 3.120 B/cycle |
| Generic indexed store | 3.878 B/cycle |

页脚只保留：

```text
vrgather：0 AXI byte，独立的 register/permute reference
```

### 讲稿

本轮 Roofline 首先测量 Ara VLSU 到 testbench RAM 的物理 AXI payload。

连续 load、store 和 copy 的实测上限分别为 7.053、7.947 和 3.657 B/cycle。带索引的数据访问下降到约 3.1–3.9 B/cycle，说明访问形式会显著改变可达到的 AXI 吞吐。

Automorphism 还需要计入 precomp read、gathered coefficient read 和 output write。`vrgather` 没有 AXI payload，属于源数据已经位于寄存器时的 permute reference。

这一层只约束 AXI 路径，不能覆盖 VRF、functional unit 和 modular reduction 的执行代价。

## Slide 2：Composite Execution Roofline

### 页面内容

标题：`Composite Execution Roofline`

| Operator | Full | Best register-only |
|---|---:|---:|
| Barrett | 0.04907 reductions/cycle | 0.06709 |
| ModDown | 0.03757 updates/cycle | 0.05090 |
| Modular MAC | 0.04137 MAC/cycle | 0.05507 |
| NTT butterfly | 0.04908 butterflies/cycle | 0.08056 |

右侧或页脚：

```text
Full / execution reference：
Barrett 0.731，ModDown 0.738，MAC 0.751，NTT 0.609
```

### 讲稿

第二层加入 composite execution reference。register-only 实验去除 timed load/store，保留实际 RVV arithmetic chain 和 loop dependency；full 版本保留完整数据流。

Barrett 的 full throughput 为 0.04907 reductions/cycle，独立工作流达到 0.06709。ModDown、MAC 和 NTT 也存在 full 与 register-only 的明显差距。

四个算子的 full throughput 同时低于匹配的 I/O reference 和 execution reference。现有 reference 只能说明存在复合执行损失，无法唯一确定限制资源。

## Slide 3：Roofline 结论与 RTL 下钻依据

### 页面内容

标题：`Roofline → Microarchitecture Attribution`

页面中心放三层图：

```text
AXI payload
    ↓
Full / I/O / register-only execution
    ↓
FU cadence + operand path + dependency gap + body II
```

底部只放三条：

- 四类复合算子：`unresolved`
- 需要观察 functional unit、operand transport 和 dependency
- Barrett 作为第一条完整归因路径

### 讲稿

Roofline 给出了性能地图，但 reference 之间的差距无法直接归因到单一资源。AXI payload、MFPU operand path、VRF event 和其他 functional unit 的观测需要分层处理，不能把这些事件直接相加为 stall cycles。

因此后续分析转向 Barrett 的 instruction identity、functional-unit accept、writeback、operand pop、dependency gap 和 steady-state body II。

Barrett 适合做第一条完整归因路径：它是 FHE 中反复出现的模约减原语，元素间主要是 lane-local arithmetic，correction instruction graph 也足够清晰。

## Slide 4：Barrett Correction 分解

### 页面内容

标题：`Barrett Correction：Baseline Bottleneck`

中心图：

```text
initial residual
       ↓
   vmsleu       MASK
       ↓
 masked vsub   ALU
       ↓
   vmsleu       MASK
       ↓
 masked vsub   ALU
       ↓
 final residual
```

旁边只放关键数据：

| Metric | Baseline |
|---|---:|
| Correction latency | 53.75 cycles |
| MASK events/body | 16 |
| Steady body II | 162.984 cycles |

### 讲稿

Baseline correction 包含两次 compare 和两次 masked subtraction。

RTL trace 显示，MASK path 产生 predicate candidate、grant、valid 和 mask queue 事件。后继 masked ALU 需要等待 predicate materialization 和 consumer handoff，correction chain 的平均 latency 为 53.75 cycles。

在 steady state 中，每个 body 包含 16 次 MASK accept，body II 的均值为 162.984 cycles。性能损失集中在 predicate/mask dependency 及其后续 handoff。

## Slide 5：Candidate S 与 A/B 结果

### 页面内容

标题：`Candidate S：Predicate Path → Data Path`

左侧图：

```text
initial residual
       ↓
      vsub       ALU
       ↓
     vminu       ALU
       ↓
      vsub       ALU
       ↓
     vminu       ALU
       ↓
 final residual
```

右侧只放 A/B 主结果：

| Metric | Baseline | Candidate S |
|---|---:|---:|
| Full hw-cycles | 83,457 | 68,610 |
| Cycles/element | 20.3752 | 16.7505 |
| Reduction | — | **17.79%** |
| Speedup | 1.0000× | **1.2164×** |

页脚：

```text
Correction latency：53.75 → 26.00 cycles
Body II：162.984 → 133.984 cycles
MASK events/body：16 → 0
```

### 讲稿

Candidate S 使用无 mask 的 `vsub(res, q)` 和 `vminu(res, t)`，将两段 compare plus masked subtraction 改写为普通 data-path instruction chain。

Baseline 和 Candidate S 使用相同的输入、编译参数、VL、lane 配置和循环结构。完整 Barrett 从 83,457 cycles 降到 68,610 cycles，cycle reduction 为 17.79%，speedup 为 1.2164×。

Candidate S 的 correction latency 降至 26 cycles，body II 降至 133.984 cycles，MASK accept events 降为 0。ALU events/body 从 88 增加到 104，MFPU events/body 保持 40；压力从 predicate path 转移到普通 ALU data path。

## Slide 6：结论与下一步

### 页面内容

标题：`Conclusion`

三条结论：

1. Roofline 将 FHE kernel 的性能问题定位到 AXI、execution 和 microarchitecture 三层；四类复合算子仍保持 `unresolved`。
2. Barrett 的主要损失来自 correction predicate/mask dependency。
3. Candidate S 将完整 Barrett cycle 降低 **17.79%**。

页面底部放 cycle closure：

```text
Steady-state overlap：14,819 cycles
Launch / drain / edge：28 cycles
Total delta：14,847 cycles

14,819 + 28 = 14,847
```

下一步只放一句：

```text
在 ModDown、module-acc 等真实 kernel 中重新验证迁移性。
```

### 讲稿

Roofline 证明 generic AXI roof 和 register-only reference 都不足以唯一解释 FHE kernel 的执行性能，后续需要结合 RTL event 做微架构归因。

Barrett 的 RTL 分解定位到 correction predicate/mask dependency。Candidate S 移除 MASK path 后，correction latency 和 steady-state body II 同时下降。

完整 kernel 的 cycle delta 为 14,847 cycles。其中 steady-state body overlap 贡献 14,819 cycles，launch、drain 和 edge 区间贡献 28 cycles，完成总差值闭环。

下一步在 ModDown、module-acc 等包含相似 correction pattern 的真实 kernel 中重新进行 A/B，检查 register allocation、instruction scheduling、VRF transport 和 ALU pressure。

## 网页版 PPT 制作 Prompt

```text
请制作一份中文科研组会汇报 PPT，共 6 页，主题为：

《从 Roofline 到 Barrett RTL 优化》
副标题：Ara2 上 FHE Barrett Kernel 的性能归因与 Candidate S

听众熟悉计算机体系结构、RISC-V/RVV、Ara2 和 FHE。PPT 采用技术报告风格，页面文字极少，主要使用数据流图、对比表和简洁的数值图。不要使用装饰性照片、无关插画或虚构数据。

严格使用以下 6 页结构：

第 1 页：Physical AXI Roofline
数据：unit-stride load 7.053 B/cycle；unit-stride store 7.947 B/cycle；unit-stride copy 3.657 B/cycle；generic indexed load 3.120 B/cycle；generic indexed store 3.878 B/cycle。
标注：vrgather 为 0 AXI byte，属于 register/permute reference。Automorphism 的 precomp read、gathered read 和 output write 都需要计入。

第 2 页：Composite Execution Roofline
数据：
- Barrett：full 0.04907 reductions/cycle，best register-only 0.06709，full/execution reference 0.731
- ModDown：full 0.03757 updates/cycle，best register-only 0.05090，full/execution reference 0.738
- Modular MAC：full 0.04137 MAC/cycle，best register-only 0.05507，full/execution reference 0.751
- NTT butterfly：full 0.04908 butterflies/cycle，best register-only 0.08056，full/execution reference 0.609
明确标注：四类算子均为 unresolved。禁止写成 memory-bound、compute-bound 或 ISA-ready。

第 3 页：Roofline 结论与 RTL 下钻依据
画三层流程：AXI payload → full/I/O/register-only execution → FU cadence + operand path + dependency gap + body II。
只保留三条文字：四类复合算子 unresolved；需要 functional-unit、operand transport 和 dependency 观测；Barrett 作为第一条完整归因路径。

第 4 页：Barrett Correction 分解
画 Baseline 路径：initial residual → vmsleu/MASK → masked vsub/ALU → vmsleu/MASK → masked vsub/ALU → final residual。
展示：correction latency 53.75 cycles；MASK events/body 16；steady body II 162.984 cycles。
说明 predicate materialization、mask queue 和 masked ALU handoff 延长 correction chain。

第 5 页：Candidate S 与 A/B 结果
画 Candidate S 路径：initial residual → vsub/ALU → vminu/ALU → vsub/ALU → vminu/ALU → final residual。
说明：Candidate S 使用无 mask 的 vsub + vminu，将 correction 改为普通 data path。
展示主结果：Baseline 83,457 cycles；Candidate S 68,610 cycles；reduction 17.79%；speedup 1.2164×；cycles/element 从 20.3752 降到 16.7505。
页脚展示：correction latency 53.75 → 26.00；body II 162.984 → 133.984；MASK events/body 16 → 0。

第 6 页：结论
展示三条结论：
1. Roofline 将问题定位到 AXI、execution 和 microarchitecture 三层，四类复合算子仍为 unresolved。
2. Barrett 的主要损失来自 correction predicate/mask dependency。
3. Candidate S 将完整 Barrett cycle 降低 17.79%。
展示 cycle closure：steady-state overlap 14,819 cycles；launch/drain/edge 28 cycles；total delta 14,847 cycles；14,819 + 28 = 14,847。
下一步：在 ModDown、module-acc 等真实 kernel 中重新验证迁移性。

设计要求：
- 深蓝表示 baseline，青色表示 Candidate S，橙色表示性能变化。
- 指令使用等宽字体。
- 图表保留单位，数据使用精确值。
- 每页最多 3 个主要视觉元素。
- 页面只放短语和数字，完整解释放入演讲者备注。
- 演讲者备注使用直接陈述句，避免反问、自问自答、口水话和比较型转折。
- 不混用 Roofline V2a fenced Barrett 的 83,467 cycles 与 Candidate S A/B 的 83,457 → 68,610 cycles。Roofline 页使用 normalized throughput，Candidate S 页使用 A/B cycle 数据。
```

## 数据口径

Roofline 文档中的正式 V2a fenced Barrett 是 `83,467 cycles`；Candidate S A/B 使用的是 `83,457 → 68,610 cycles`。两组数据属于不同计时工件。PPT 中按 Prompt 的页面边界分别使用。
