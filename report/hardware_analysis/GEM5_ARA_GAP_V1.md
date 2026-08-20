# gem5 与 Ara 参数差异调研报告

日期：2026-07-12

本文是一个持续追加的调研报告，用来拆解：

```text
为什么 gem5 和 Ara 上不同任务的 cycle / speedup 差距不一样？
这些差距分别更可能来自 compute、memory、control，还是 cache / O3 参数？
```

原则：

- 不把 gem5 和 Ara 当成同一硬件的两个实现；
- 不先假设某个 kernel 有问题；
- 先拆 gem5 参数，再映射任务类型；
- 后续每次分析都追加为“第 N 次回答”。

## 压缩结论

如果只关注 **speedup**，现在的结论可以压成一句话：

```text
compute 参数主要造成 gem5 和 Ara 绝对 cycles 差四五倍，但 scalar 和 RVV 一起缩放，所以加速比结构没有明显坏掉；
memory / layout 参数才更容易造成加速比差距，因为 gem5 的 O3 + vector LSU + cache 假设比 Ara RTL 强很多。
```

也就是说：

```text
compute gap:
  更像绝对 cycle scale gap。

memory/layout gap:
  更像 speedup structure gap。
```

## 目录

1. [第 1 次回答：gem5 参数分层](#第-1-次回答gem5-参数分层)
2. [第 2 次回答：从参数到任务类型的判断框架](#第-2-次回答从参数到任务类型的判断框架)
3. [第 3 次回答：已有任务的第一轮分类](#第-3-次回答已有任务的第一轮分类)
4. [第 4 次回答：三个锚点的定量拆解](#第-4-次回答三个锚点的定量拆解)
5. [第 5 次回答：memory 侧模块拆解与加速比反推](#第-5-次回答memory-侧模块拆解与加速比反推)
6. [第 6 次回答：unit-stride load/store](#第-6-次回答unit-stride-loadstore)
7. [第 7 次回答：indexed load / memory gather](#第-7-次回答indexed-load--memory-gather)
8. [第 8 次回答：scratch / multi-buffer traffic](#第-8-次回答scratch--multi-buffer-traffic)

---

## 第 1 次回答：gem5 参数分层

这一轮只拆 gem5 参数，不讨论具体 kernel。

gem5 里可能导致和 Ara 差距的参数，不是一个开关，而是四组机制：

```text
compute FU
vector load/store FU
O3 core resources
cache / memory system
```

### 1. Compute 相关参数

来源：

```text
gem5-model/func_units.py
```

关键配置：

```text
CustomSIMD.count = 2

SimdAdd   latency = 2, pipelined
SimdAlu   latency = 4, pipelined
SimdMult  latency = 5, pipelined
SimdShift latency = 3, pipelined
SimdCmp   latency = 4, pipelined
SimdConfig 默认很轻
```

这组参数影响：

```text
vmul / vmulh
vadd / vsub
vsll / vsrl
mask compare
vsetvl / vector config
```

如果一个 kernel 主要是规整的：

```text
load -> multiply/reduce -> add/sub -> store
```

那它在 gem5 里会受益于：

```text
2 个 SIMD compute FU
固定低 latency
pipelined multiply
没有真实 Ara lane / VRF / bypass / operand queue 细节
```

所以 compute-heavy 任务如果 gem5 和 Ara 差距大，优先怀疑 compute 抽象；如果差距不大，说明 compute 不是主要矛盾。

### 2. Vector memory 相关参数

最敏感的配置：

```text
CustomSIMDLdSt.count = 8
```

op class 包含：

```text
SimdUnitStrideLoad/Store
SimdStridedLoad/Store
SimdIndexedLoad/Store
SimdSegmentedLoad/Store
SimdWholeRegisterLoad/Store
```

这意味着 gem5 里 unit-stride、strided、indexed 都进入一个抽象的 SIMD load/store FU 模型。它会经过 cache / memory timing，但 FU 层没有真实 Ara VLSU 的很多限制。

Ara 里真实会有：

```text
地址生成吞吐限制
strided / indexed 访存拆分
VRF 写回 / 读端口压力
bank conflict
AXI 请求组织
load/store 与 vector pipeline 的耦合
```

所以只要任务里有大量：

```text
strided load/store
indexed load/store
gather/scatter
layout copy
permutation table
```

gem5 就可能明显比 Ara 乐观。

这组参数最可能解释“有些任务差距特别大”。

### 3. O3 core 资源

来源：

```text
gem5-model/main.py
```

关键配置：

```text
RiscvO3CPU
ROB = 630
IQ = 630
LQ = 630
SQ = 100
issueWidth = 12
renameWidth = 12
dispatchWidth = 8
numPhysVecRegs = 768
forward/backComSize = 100 / 100
```

这组参数不是 RVV 专属，但会强烈影响实际 workload。

它帮 gem5 做几件事：

```text
容纳很多 in-flight load
隐藏 cache / memory latency
让标量地址计算和 vector 指令重叠
减少 loop / control 对吞吐的伤害
给 vector register rename 足够空间
```

所以一些“看起来是 vector kernel，但其实有不少标量控制 / 地址计算 / 循环调度”的任务，gem5 也会更乐观。

这类差距不是纯 compute，也不是单纯 memory，而是：

```text
O3 latency hiding + large queues
```

### 4. Cache / memory system

来源：

```text
gem5-model/caches.py
```

关键配置：

```text
L1D = 64 KiB, 4-way, latency 2
L2  = 1 MiB, 16-way, latency 5
L3  = 32 MiB, 16-way, latency 20
cache line = 128 B
L1 stride prefetcher
L2 tagged prefetcher degree = 8
DDR3_1600_8x8
```

这对这些模式很友好：

```text
连续数组
可预测 stride
table 重复访问
多轮 reuse
大 working set 但能落在 L3
```

所以如果某个任务在 gem5 上有很好的 cache 行为，而 Ara 的裸 RTL / VLSU 路径没有等价层次或没有同样的 latency hiding，差距也会出现。

### 5. 第一轮判断

对于每个任务，不应该先看名字，应该先看它的指令 / 访存形态：

```text
A. 规整 compute 型
主要参数：SimdMult / SimdAlu / CustomSIMD.count
预期：gem5 和 Ara 差距可能有，但不一定爆炸

B. unit-stride memory + compute 型
主要参数：CustomSIMD + cache line + L1/L2
预期：差距中等

C. strided / indexed / layout 型
主要参数：CustomSIMDLdSt.count, SimdStrided/Indexed, O3 LQ, cache
预期：gem5 可能明显乐观，Ara 差距大

D. control-heavy 小 kernel
主要参数：O3 width, ROB/IQ, dispatch, SimdConfig
预期：gem5 可以隐藏很多控制开销，Ara 小规模下吃亏
```

所以“为什么一些任务差距大，一些差不多”，第一轮答案是：

```text
差不多的任务：
  大概率是规整 compute 或 unit-stride compute，
  gem5 的抽象和 Ara 的真实路径没有严重偏离。

差距大的任务：
  大概率包含 strided / indexed / gather / layout copy，
  或者依赖 O3 大窗口隐藏地址计算和 memory latency。
```

---

## 第 2 次回答：从参数到任务类型的判断框架

这一轮开始把第 1 次回答里的参数，变成一个后续可复用的分类方法。仍然不跑测试，也不改 benchmark。

### 1. 不直接用 speedup 做第一指标

gem5 和 Ara 的 scalar 口径不等价：

```text
gem5 scalar:
  O3 CPU + SE mode + 当前 cache/memory hierarchy

Ara scalar:
  CVA6 / bare-metal app 内的 scalar reference 或手写 scalar path
```

因此直接比较：

```text
scalar / RVV speedup
```

容易把 scalar 平台差异混进来。

更好的第一指标是：

```text
RVV cycles / element
RVV cycles / logical operation
RVV cycles / byte moved
RVV cycles / vector instruction pattern
```

speedup 可以保留，但应该作为第二层解释。

### 2. 参数影响路径

可以把 gem5 参数影响路径写成下面这张表：

| 参数组 | 直接影响 | 典型受益任务 | 和 Ara 差距可能来源 |
|---|---|---|---|
| `CustomSIMD.count` / `SimdMult` / `SimdAlu` | vector arithmetic throughput | 规整模乘、加减、MAC | Ara lane pipeline、VRF 端口、operand queue、真实乘法路径 |
| `CustomSIMDLdSt.count` | vector memory op 并行度 | copy、layout、strided/indexed load/store | Ara VLSU 地址生成、拆分、AXI 请求、VRF 写回 |
| `SimdStrided/IndexedLoad/Store` 抽象 | 非连续访存成本 | permutation、gather/scatter、table-driven layout | gem5 没有精确建模 gather/scatter network 和 bank conflict |
| ROB/IQ/LQ/SQ 大小 | latency hiding / in-flight ops | memory-heavy 或 control-heavy loop | Ara dispatch 和 in-order-ish 控制路径无法等价隐藏 |
| `numPhysVecRegs=768` | vector rename / 寄存器压力缓解 | 多临时变量 RVV kernel | Ara 真实 VRF bank/port/layout 约束 |
| cache hierarchy / prefetcher | locality / bandwidth / miss hiding | streaming、可预测 stride、table reuse | Ara benchmark memory path 与 gem5 cache 层次不等价 |

这张表的用法是：先看任务形态，再猜它最敏感的参数，而不是先看结果倒推。

### 3. 四类任务的预期差距

#### A. Compute-dominant

形态：

```text
unit-stride load
vmul / vmulh
vadd / vsub
shift / compare
unit-stride store
```

主要 gem5 参数：

```text
CustomSIMD.count
SimdMult latency
SimdAdd / SimdAlu latency
SimdShift latency
```

预期：

```text
如果 gem5 和 Ara 差距不大：
  说明 Ara lane compute 吞吐和 gem5 抽象 compute 假设没有差太远。

如果 gem5 明显更快：
  优先怀疑 compute FU latency/count、真实 VRF/operand queue/writeback 成本。
```

#### B. Unit-stride memory + compute

形态：

```text
连续读写
中等算术密度
少量 table 访问
```

主要 gem5 参数：

```text
CustomSIMD.count
CustomSIMDLdSt.count
L1D/L2/cache line
O3 LQ
```

预期：

```text
差距通常中等。
如果 working set 小，gem5 的 cache 优势会比较明显。
如果算术密度高，compute 参数更重要。
```

#### C. Layout / permutation / non-unit-stride

形态：

```text
strided load/store
indexed load/store
gather/scatter
permutation table
多 buffer copy / transpose
```

主要 gem5 参数：

```text
CustomSIMDLdSt.count = 8
SimdStridedLoad/Store 抽象
SimdIndexedLoad/Store 抽象
O3 LQ = 630
cache line = 128 B
prefetcher
```

预期：

```text
这是最可能出现 gem5 和 Ara 大差距的类型。
```

原因：

```text
gem5:
  非连续 vector memory op 被放进抽象 opClass + cache timing。

Ara:
  真实 VLSU / 地址生成 / VRF 写回 / memory request 组织都会显性出现。
```

#### D. Control-heavy / short-vector / small-N

形态：

```text
短 loop
频繁 vsetvl / vsetvli
小规模数据
标量地址计算比例高
kernel launch / dispatch 成本占比高
```

主要 gem5 参数：

```text
RiscvO3CPU
issueWidth / dispatchWidth
ROB/IQ
SimdConfig
branch/control handling
```

预期：

```text
gem5 可能把控制成本隐藏得更好。
Ara 可能因为 dispatch / vector unit startup / fence / benchmark wrapper 显得更慢。
```

### 4. 后续分析时每个任务都填这张表

后续每个任务先填：

| 字段 | 含义 |
|---|---|
| 指令形态 | compute / unit-stride / strided / indexed / control |
| 数据规模 | working set 大小，是否 fit cache |
| 算术密度 | 每 byte 大概多少 ALU/mul |
| gem5 敏感参数 | 哪些参数最可能让它变快 |
| Ara 真实瓶颈 | lane / VLSU / dispatch / memory / VRF |
| 预期 gap | 小 / 中 / 大 |
| 现有观察 | 用已有日志，不新跑 |

这比直接说“某任务慢”更稳，因为它能解释：

```text
为什么同一个 gem5 配置下，有些任务和 Ara 接近，有些任务差很远。
```

---

## 第 3 次回答：已有任务的第一轮分类

这一轮只用已有报告和代码形态做分类，不新增测试。目标不是给最终结论，而是先把“哪些任务该怀疑 compute，哪些任务该怀疑 memory/layout”分开。

### 1. 先看 Ara 侧已有任务的结构信号

已有 Ara 小任务表里几个关键结果：

| app | Ara hw-cycles | Ara speedup 大致量级 | 第一印象 |
|---|---:|---:|---|
| `fhe_barrett` | 83457 | 约 7.05x | 规则 lane-local modular arithmetic |
| `fhe_modadd_direct` | 72206 | 约 5.28x | 简单 elementwise arithmetic |
| `fhe_ntt_bfly` | 83467 | 约 3.07x | butterfly arithmetic，但不是完整 workload |
| `fhe_auto_precomp` | 26635 | 约 3.76x | indexed gather + sequential store |
| `fhe_copy_layout` | 104539 | 约 3.06x | bulk layout movement |
| `fhe_moddown_step` | 753307 | 约 1.99x | modular chain + memory + correction |
| `fhe_signed_decomp_direct` | 1243144 | 约 1.47x | shift/mask/decomposition + scratch/data movement |
| `fhe_evalrotate_like` | 1622455 | 约 1.8-2.0x | mixed dataflow，leaf kernel 收益被组合稀释 |
| `fhe_matvec_like` | 152784 | 约 4.45-4.75x | arithmetic composite，当前轻量参数下收益较好 |

这里不能直接按 cycles 排序，因为每个任务规模不同。更有价值的是：

```text
规则 arithmetic 的 speedup 通常更高；
layout / decomposition / mixed dataflow 的 speedup 明显低；
复合 workload 会把 leaf kernel 的收益稀释。
```

### 2. 第一轮分类表

| 类别 | 任务 | 主要形态 | 最可疑 gem5 参数 | 预期 Ara 真实瓶颈 | 当前判断 |
|---|---|---|---|---|---|
| 规则 compute | `fhe_barrett` | unit-stride load/store + `vmulhu/vmul/shift/sub` | `SimdMult`, `SimdShift`, `CustomSIMD.count` | lane multiplier、VRF read/write、operand queue | 适合用来判断 compute 参数差异 |
| 规则 compute | `fhe_modadd_direct`, `fhe_evaladd_like` | elementwise add/sub/correction | `SimdAdd`, `SimdAlu`, vector issue | lane ALU + memory bandwidth | 已被 RVV 覆盖较好，不太像主要 gap 来源 |
| compute + reduction chain | `fhe_poly_mac_direct`, `fhe_evalmult_pt_like` | modular MAC / modular multiply chain | `SimdMult`, `SimdAdd`, `SimdShift`, register pressure | multiply-high、Barrett chain、writeback | 比单独 add 更接近真实 FHE arithmetic |
| unit-stride data movement | `fhe_copy_layout` | bulk copy / layout assembly | `CustomSIMDLdSt.count`, cache line, L1/L2 | VLSU bandwidth、store path、memory request | 不是 indexed，但仍能显著稀释收益 |
| indexed / permutation | `fhe_auto_precomp` | `vle32` index + `vloxei64` gather + `vse64` | `SimdIndexedLoad`, `CustomSIMDLdSt.count`, O3 LQ | indexed address generation、gather request、VRF writeback | 如果 gem5/Ara 差距大，优先怀疑 memory model |
| mixed modular chain | `fhe_moddown_step` | subtract correction + vector-scalar Barrett + multiple arrays | compute FU + vector LSU + O3 latency hiding | compute/memory/control 混合 | 不是单一 Barrett，不能只用 compute 解释 |
| decomposition/control | `fhe_signed_decomp_direct` | shift/mask/digit decomposition + scratch traffic | `SimdShift`, `SimdAlu`, O3 ROB/IQ, cache | scratch movement、digit loop、dispatch/control | Ara/gem5 差异风险点，应单独分析 |
| workload-like mixed | `fhe_evalrotate_like` | automorph + copy + FastKS + ModDown | 全部：compute、LSU、O3、cache | dataflow 组合、layout、modular chain | leaf kernel speedup 不能外推到它 |
| workload-like arithmetic | `fhe_matvec_like`, `fhe_tfhe_bootstrap_like` | automorph/NTT-like + modular MAC/decomp | compute + memory，视组成比例 | mixed | 只能当 synthetic composite，不当完整 OpenFHE 结论 |

### 3. 关键判断：先分“规则算术”和“数据组织”

现在最重要的不是继续列所有 kernel，而是把两个问题分开：

```text
问题 A：gem5 的 compute 参数是不是比 Ara 乐观？
问题 B：gem5 的 memory/layout 参数是不是比 Ara 更乐观？
```

用于看问题 A 的任务应该是：

```text
fhe_barrett
fhe_modadd_direct
fhe_poly_mac_direct
fhe_fastks_inner
```

这些任务的共同特点是访存相对规整。如果它们和 Ara 的趋势接近，就说明 compute 抽象不是最大问题；如果它们差距也很大，再回头看 `SimdMult` latency/count、lane throughput、VRF/writeback。

用于看问题 B 的任务应该是：

```text
fhe_auto_precomp
fhe_copy_layout
fhe_moddown_step
fhe_signed_decomp_direct
fhe_evalrotate_like
```

这些任务包含 indexed gather、bulk movement、scratch、multi-buffer dataflow 或复合链条。这里如果 gem5 更乐观，优先怀疑：

```text
CustomSIMDLdSt.count = 8
SimdIndexedLoad/Store 抽象
SimdStridedLoad/Store 抽象
O3 LQ = 630
cache line = 128 B
L1/L2 prefetch
```

### 4. 当前最可能的解释

第一轮归因可以写成：

```text
规则算术任务：
  gem5 与 Ara 的差距主要来自 compute FU 抽象和真实 lane/VRF/dispatch 差异。
  但这类任务在 Ara 上通常仍能得到较好 RVV speedup。

数据组织任务：
  gem5 与 Ara 的差距更可能来自 vector memory op 抽象、O3 大窗口、cache/prefetch。
  这类任务在 Ara 上更容易出现 speedup 被压低。

复合任务：
  不应该从单个 leaf kernel 推断。
  它们会把 compute、layout、memory、control 的成本叠在一起。
```

这解释了为什么有些任务“看起来差不多”，有些任务差距很大：

```text
如果任务主要是 lane-local arithmetic，gem5 的理想化程度虽然存在，但不会完全改变任务结构；
如果任务依赖 indexed/strided/layout/dataflow，gem5 的 O3 + 抽象 vector LSU 会更容易给出乐观结果。
```

### 5. 下一步只做一个小范围深入

下一轮不需要扩大到所有任务。建议只挑两个 anchor：

```text
compute anchor: fhe_barrett
memory/layout anchor: fhe_auto_precomp 或 fhe_copy_layout
```

然后分别回答：

```text
这个 anchor 的指令形态是什么？
gem5 哪些参数会偏向它？
Ara 哪些真实结构会限制它？
现有结果是否符合预期？
```

这样比直接分析十几个任务更稳，也更容易解释给别人听。

---

## 第 4 次回答：三个锚点的定量拆解

这一节只分析已有数字，不引入新测试。这里不用“speedup 大/小”做第一判断，而是把 cycle 拆成单位成本。

### 1. Barrett：compute 型锚点

Barrett 的 RVV kernel 形态很干净：

```text
vle64(a)
vle64(b)
vmulhu / vmul
shift / or
vmulhu / vmul
shift / or
vmul
sub / compare / conditional sub
vse64(out)
```

它没有 indexed load，没有 strided store，也没有 layout permutation。因此 Barrett 这组数字主要约束 compute 参数，而不是 memory-layout 参数。

已有数字：

| 平台 | scalar cycles | RVV cycles | N | scalar cyc/e | RVV cyc/e | speedup |
|---|---:|---:|---:|---:|---:|---:|
| gem5 `bench_barrett`, q~50bit | 121447 | 18482 | 4096 | 29.65 | 4.51 | 6.57x |
| Ara `fhe_barrett` | 588915 | 83457 | 4096 | 143.78 | 20.38 | 7.06x |

这组数字能推出三件事。

第一，gem5 和 Ara 的绝对 RVV 吞吐不同：

```text
Ara RVV cyc/e / gem5 RVV cyc/e
= 20.38 / 4.51
= 4.52x
```

第二，scalar 绝对吞吐也不同，而且比例接近：

```text
Ara scalar cyc/e / gem5 scalar cyc/e
= 143.78 / 29.65
= 4.85x
```

第三，正因为 scalar 和 RVV 都一起慢了约 4.5-4.9x，所以 speedup 反而接近：

```text
gem5 speedup = 6.57x
Ara speedup  = 7.06x
```

这说明 Barrett 上看到的主要不是“RVV memory 模型导致 speedup 崩掉”，而是两个平台的基础执行速率不同。gem5 的 O3 + SIMD opClass 抽象给了更低的绝对 cycles/e；Ara 的真实 RTL 给了更高的绝对 cycles/e。但二者对 scalar 和 RVV 的相对改善幅度接近。

Barrett 对参数归因的约束是：

```text
这组数据不能证明 gem5 的 vector LSU 是主因；
它证明 compute leaf kernel 在两边都是可向量化的；
它也证明 gem5 绝对 cycle 不能映射到 Ara RTL cycle。
```

对应 gem5 参数：

```text
SimdMult latency = 5, pipelined
SimdShift latency = 3
SimdAlu/Add latency = 2-4
CustomSIMD.count = 2
RiscvO3CPU issue / rename / dispatch
```

对应 Ara 真实结构：

```text
2-lane 64-bit datapath
真实 lane pipeline
真实 VRF read/write
真实 operand queue / writeback
CVA6-to-Ara dispatch
```

Barrett 的结论不是“memory 不是问题”，而是更窄：

```text
在一个几乎没有 layout/permutation 的 kernel 上，gem5/Ara 差距已经有 4.5x 的绝对 RVV cyc/e。
这个 4.5x 是 compute/O3/RTL 基线差异，不需要引入 indexed memory 才能解释。
```

### 2. Auto precomp：indexed memory 锚点

`fhe_auto_precomp` 的核心 RVV 形态是：

```text
vle32(precomp index)
vzext 32->64
vsll index * 8
vloxei64(src, byte_offset)
vse64(dst)
```

这和 Barrett 完全不同。它每个元素没有长 modular multiply chain，核心成本是 indexed load。

Ara 数字：

| app | scalar cycles | RVV cycles | N | scalar cyc/e | RVV cyc/e | speedup |
|---|---:|---:|---:|---:|---:|---:|
| `fhe_auto_precomp` | 100455 | 26635 | 4096 | 24.53 | 6.50 | 3.77x |

这个结果和 Barrett 对比：

| app | RVV cyc/e | speedup | 核心成本 |
|---|---:|---:|---|
| `fhe_barrett` | 20.38 | 7.06x | modular multiply/reduction chain |
| `fhe_auto_precomp` | 6.50 | 3.77x | indexed gather + store |

这两行容易被误读。`auto_precomp` 的 RVV cyc/e 比 Barrett 小，不表示 indexed memory 比 compute 更强；因为它每个元素做的工作少得多。更有用的是 speedup：它只有 3.77x，而 Barrett 是 7.06x。

这个差异来自 scalar 和 RVV 的可压缩程度：

```text
Barrett scalar: 每元素一串 128-bit scalar multiply/reduction，RVV 压缩空间大。
Auto precomp scalar: 每元素一次 table index + load + store，标量本来就短，RVV 主要压缩 loop 和多个独立 load。
```

因此 `auto_precomp` 对 gem5 参数的约束是：

```text
它直接触碰 SimdIndexedLoad / CustomSIMDLdSt / LQ / cache；
它不能用 SimdMult latency 解释；
它的 Ara speedup 低于 Barrett，说明 indexed memory 的向量化收益不等价于 arithmetic 的向量化收益。
```

对应 gem5 参数：

```text
CustomSIMDLdSt.count = 8
SimdIndexedLoad
LQEntries = 630
cache line = 128 B
L1/L2 prefetch and cache hierarchy
```

对应 Ara 真实结构：

```text
indexed address generation
gather request issue
返回数据重组
VRF writeback
VLSU 与 memory path 的实际节奏
```

这组数据能明确排除一件事：

```text
不能把所有 gem5/Ara 差异都归到 compute。
```

因为 `auto_precomp` 几乎不含 heavy compute，仍然表现出与 Barrett 不同的 RVV speedup 结构。

### 3. Copy layout：unit-stride memory 锚点

`fhe_copy_layout` 的 RVV 形态更简单：

```text
vle64(src)
vse64(dst)
```

它没有 indexed gather，也没有 modular arithmetic。它测的是 bulk data movement。

Ara 数字：

```text
N = 4096
sizePart = 3
sizeComp = 5
total copied limbs = 8
total copied uint64 = 4096 * 8 = 32768
hw-cycles = 104539
```

单位成本：

```text
104539 / 32768 = 3.19 cycles / copied uint64
```

对比：

| app | RVV unit cost | 形态 |
|---|---:|---|
| `fhe_copy_layout` | 3.19 cyc/copied uint64 | unit-stride load + store |
| `fhe_auto_precomp` | 6.50 cyc/element | indexed load + store |
| `fhe_barrett` | 20.38 cyc/element | modular arithmetic chain |

这三行把 memory 进一步拆开了：

```text
unit-stride copy < indexed gather < modular arithmetic chain
```

按单位元素成本看，copy 最轻。但 `fhe_copy_layout` 的总 cycles 是 104539，比 Barrett 的 83457 还高。原因不是单元素更贵，而是它搬的数据总量大：

```text
copy_layout:
  32768 个 uint64 被搬运

barrett:
  4096 个元素做 modular multiply
```

所以对 workload 来说，不能只看 per-element kernel 成本。memory/layout 的危险在于：

```text
单次操作便宜；
重复次数和总数据量大；
总 cycles 可以追上甚至超过 arithmetic leaf kernel。
```

这对 gem5 参数的含义是：

```text
如果 gem5 的 cache line、L1/L2、O3 LQ、SIMD load/store FU 把 streaming copy 吞吐建得很强，
那么 layout-heavy workload 在 gem5 上会比 Ara 更容易显得便宜。
```

这不是猜测，而是由 `copy_layout` 的单位成本和总成本同时成立推出的：

```text
单位成本低，不代表总成本低。
数据组织类操作必须按 bytes moved / repetitions 看。
```

### 4. ModDown：为什么复合链条不能用 Barrett 外推

`fhe_moddown_step` 的 Ara 数字：

```text
N = 4096
sizeQ = 7
hw-cycles = 753307
```

按 `N * sizeQ` 粗折算：

```text
753307 / (4096 * 7) = 26.27 cycles / coefficient-limb
```

这比 Barrett 的 `20.38 cyc/e` 还高。原因不需要猜，它的 kernel 形态已经不是单个 Barrett：

```text
load s
load w
diff = s - w
borrow correction
vector-scalar modular multiply
conditional subtract
store out
outer structure over limbs / basis
```

所以：

```text
Barrett = isolated modular multiply/reduction
ModDown = subtract/correction + modular multiply + memory over multiple limbs
```

这解释了一个重要现象：

```text
单独 Barrett 有 7x；
ModDown 只有约 2x。
```

不是因为 Barrett 结果错，而是因为 ModDown 的可向量化收益被这些部分分摊：

```text
多数组 load
correction / compare / merge
vector-scalar reduction
store
loop over sizeQ
```

对应 gem5 参数也从纯 compute 扩展成混合参数：

```text
SimdMult / SimdShift / SimdAlu
CustomSIMDLdSt
ROB/IQ/LQ
cache hierarchy
```

这节能推出：

```text
不能用 Barrett 的 gem5/Ara 对齐情况，推断 ModDown 会同样对齐。
```

因为 ModDown 同时压 compute 和 memory/control。

### 5. Signed decomposition：shift/logic 不等于便宜

`fhe_signed_decomp_direct` 的 Ara 数字：

```text
N = 1024
digitsG2 = 4
reps = 16
hw-cycles = 1243144
```

粗折算：

```text
1243144 / (1024 * 4 * 16)
= 18.97 cycles / coefficient-digit
```

它的单位成本接近 Barrett 的 `20.38 cyc/e`，但它不是 multiply-heavy kernel。这说明一个具体事实：

```text
在 Ara 上，shift/mask/decomposition + scratch/data movement 可以达到和 modular arithmetic 同量级的单位成本。
```

因此不能把 `SimdShift latency = 3` 直接理解成 decomposition 会很便宜。gem5 的 opClass latency 只覆盖单条 vector shift/logic 的抽象延迟；decomposition 的实际成本还包括：

```text
digit loop
mask / sign correction
scratch buffer traffic
load/store
control and dependency
```

对应 gem5 参数：

```text
SimdShift
SimdAlu
CustomSIMDLdSt
ROB/IQ
cache
```

对应 Ara 真实结构：

```text
scratch traffic
VRF pressure
loop/control overhead
writeback
```

这节能推出：

```text
SignedDecomp 的 Ara/gem5 差异不能只看 compute FU；
它是 shift/logic + data movement + control 的组合问题。
```

### 6. 由现有数字固定下来的归因

现在可以把归因压缩成几条由现有数字支持的结论：

| 现象 | 数字依据 | 能推出的参数归因 |
|---|---|---|
| Barrett 两边 speedup 接近，但 Ara/gem5 RVV cyc/e 差 4.52x | gem5 4.51 cyc/e，Ara 20.38 cyc/e | 绝对 cycle 不可映射；compute/O3/RTL 基线不同 |
| Auto precomp RVV cyc/e 低于 Barrett，但 speedup 也低于 Barrett | 6.50 cyc/e, 3.77x vs 20.38 cyc/e, 7.06x | indexed memory 每元素工作少，但向量化压缩率低于 arithmetic |
| Copy layout 单位成本低，总 cycles 高 | 3.19 cyc/copied uint64, total 104539 cycles | layout/data movement 要按总 bytes 和重复次数计 |
| ModDown 比 Barrett 单位成本还高 | 26.27 vs 20.38 cyc/unit | 复合 modular chain 不能用 isolated Barrett 外推 |
| SignedDecomp 接近 Barrett 单位成本 | 18.97 vs 20.38 cyc/unit | shift/logic kernel 的真实成本来自 scratch/control/memory，不只是 SimdShift |

所以这节真正要表达的是：

```text
compute 侧：
  Barrett 已经说明 gem5 和 Ara 的绝对 RVV cycles 可以差 4.5x；
  但 scalar 也差 4.8x，所以只看 speedup 时，compute 参数没有造成结构性矛盾。

memory/layout 侧：
  AutoPrecomp、CopyLayout、ModDown、SignedDecomp 说明 data movement / scratch / multi-buffer chain 会改变加速比结构；
  这里才是 gem5 强参数最容易把 speedup 做高、而 Ara RTL 拉不起来的地方。
```

---

## 第 5 次回答：memory 侧模块拆解与加速比反推

这里固定一个前提：

```text
compute 侧加速比先按一致处理。
Barrett 作为 compute anchor，Ara speedup = 7.06x。
```

然后看非计算模块把总加速比压到多少。

### 1. memory-bound 不是一个模块

在 Ara 这种真实 RVV RTL 里，memory 侧至少拆成这些模块：

| 模块 | 作用 | 对应 gem5 参数 | 已有任务锚点 |
|---|---|---|---|
| unit-stride load/store | 连续读写 | `SimdUnitStrideLoad/Store`, `CustomSIMDLdSt.count`, cache line | `fhe_copy_layout` |
| indexed load | 按 index 从 memory gather | `SimdIndexedLoad`, `CustomSIMDLdSt.count`, LQ/cache | `fhe_auto_precomp` |
| address generation | 生成 byte offset / stride / indexed address | gem5 LSU opClass 抽象 + O3 address scheduling | `fhe_auto_precomp`, layout loops |
| VRF transfer | load 写 VRF，store 从 VRF 读 | gem5 不显式暴露 VRF bank/port | 所有 vector memory |
| store path | store data issue / write buffer / memory commit | `SimdUnitStrideStore`, SQ/cache | `fhe_copy_layout` |
| scratch / multi-buffer traffic | 中间 buffer 往返、多数组读写 | O3 LQ/SQ/cache | `fhe_signed_decomp_direct`, `fhe_moddown_step` |
| memory + arithmetic chain | load/store 和 arithmetic dependency 混合 | compute FU + vector LSU + O3 latency hiding | `fhe_moddown_step` |

所以 “memory 强不强” 不能只看 cache。对 Ara 来说，VLSU 地址生成、indexed request、VRF 写回、store path、scratch traffic 都是 memory 侧成本。

### 2. 已有模块的 Ara speedup

用 Ara 已有数字，把模块加速比固定下来：

| 模块锚点 | scalar cycles | hw-cycles | speedup | 含义 |
|---|---:|---:|---:|---|
| `fhe_barrett` | 588915 | 83457 | 7.06x | compute anchor |
| `fhe_copy_layout` | 319835 | 104539 | 3.06x | unit-stride memory anchor |
| `fhe_auto_precomp` | 100455 | 26635 | 3.77x | indexed memory anchor |
| `fhe_moddown_step` | 1497733 | 753307 | 1.99x | memory + modular chain |
| `fhe_signed_decomp_direct` | 1830980 | 1243144 | 1.47x | scratch/control/data movement |

这张表已经说明：

```text
compute anchor:             7.06x
unit-stride memory anchor:  3.06x
indexed memory anchor:      3.77x
moddown mixed chain:        1.99x
decomposition/scratch:      1.47x
```

因此，如果某个 workload 的 speedup 低于 3.06x，它就不能用 “compute + 普通 unit-stride memory” 解释。它里面一定有 `moddown_step` / `signed_decomp` / scratch-control 这种低于 3x 的模块。

### 3. 加速比反推公式

把 workload 简化成两部分：

```text
compute 部分 speedup = S_c
非计算部分 speedup = S_m
compute 在 scalar 时间中的占比 = f
```

总加速比：

```text
1 / S_total = f / S_c + (1 - f) / S_m
```

这里取：

```text
S_c        = 7.06  （Barrett compute anchor）
S_unit_mem = 3.06  （CopyLayout unit-stride memory）
S_idx_mem  = 3.77  （AutoPrecomp indexed memory）
S_moddown  = 1.99
S_decomp   = 1.47
```

### 4. MatVec-like：总 speedup 4.75x

已有数字：

```text
scalar = 725391
hw     = 152784
S_total = 4.75x
```

用 `S_c = 7.06` 和 `S_unit_mem = 3.06` 反推：

```text
1 / 4.75 = f / 7.06 + (1 - f) / 3.06
f = 0.628
```

解释：

```text
如果非计算部分按普通 unit-stride memory 的 3.06x 算，
MatVec-like 至少需要约 63% 的 scalar 时间落在 compute-like 部分，
才能得到 4.75x 的总加速比。
```

这说明 MatVec-like 没有被 2x 以下的低速 memory/scratch 模块主导。

### 5. TFHE-like：总 speedup 4.18x

已有数字：

```text
scalar = 177350
hw     = 42370
S_total = 4.18x
```

同样用 `S_c = 7.06` 和 `S_unit_mem = 3.06` 反推：

```text
1 / 4.18 = f / 7.06 + (1 - f) / 3.06
f = 0.473
```

解释：

```text
TFHE-like 仍然需要约 47% 的 scalar 时间是 compute-like，
否则总加速比到不了 4.18x。
```

它比 MatVec-like 的 compute 占比低，和它包含 decomposition 相关成本一致。

### 6. EvalRotate-like：总 speedup 1.99x

已有数字：

```text
scalar = 3221141
hw     = 1622455
S_total = 1.99x
```

这个数有一个强约束：

```text
1.99x < 3.06x
```

也就是说，EvalRotate-like 的整体加速比低于普通 unit-stride copy 的加速比。由此直接推出：

```text
EvalRotate-like 不能被解释成 compute(7.06x) + ordinary copy(3.06x) 的组合。
```

因为任何 `7.06x` 和 `3.06x` 的加权组合，总 speedup 都必须落在 `3.06x` 到 `7.06x` 之间，不可能低到 `1.99x`。

它必须包含低于 3x 的模块。已有低于 3x 的锚点是：

```text
fhe_moddown_step           1.99x
fhe_signed_decomp_direct   1.47x
```

用 `S_c = 7.06` 和 `S_moddown = 1.99` 反推 EvalRotate-like：

```text
1 / 1.99 = f / 7.06 + (1 - f) / 1.99
f ~= 0
```

这不是说 EvalRotate-like 没有 compute，而是说：

```text
从总 speedup 看，它的有效瓶颈已经退化到 moddown-like 低速模块这一档。
compute leaf kernel 的 7x 在总加速比里基本被低速 dataflow 模块吃掉。
```

用 `S_c = 7.06` 和 `S_decomp = 1.47` 反推：

```text
1 / 1.99 = f / 7.06 + (1 - f) / 1.47
f = 0.33
```

这表示如果低速部分按 `SignedDecomp` 的 1.47x 算，那么 EvalRotate-like 最多容纳约三分之一 compute-like 时间，整体仍会落在 1.99x。

两种反推共同说明：

```text
EvalRotate-like 的低加速比由低速 noncompute/mixed 模块决定，
不是由 compute leaf kernel 决定。
```

### 7. 对 gem5 memory 参数的含义

gem5 memory 侧强在这些地方：

```text
CustomSIMDLdSt.count = 8
SimdUnitStrideLoad/Store 抽象
SimdIndexedLoad/Store 抽象
LQEntries = 630
SQEntries = 100
cache line = 128 B
L1D 64KiB
L2 1MiB
L3 32MiB
prefetcher
O3 latency hiding
```

Ara memory 侧真实暴露：

```text
VLSU address generation
indexed request issue
load return / VRF writeback
store path
scratch traffic
dispatcher / sequencer
AXI memory path
```

所以只看 speedup 时，差异可以写成：

```text
compute:
  gem5 和 Ara 都能把 scalar 压到 RVV，speedup 结构接近；
  绝对 cycle 差主要是平台 scale。

memory/layout:
  gem5 把 vector memory、队列、cache、乱序隐藏做得强；
  Ara 的真实 VLSU/VRF/store/scratch 成本把 RVV speedup 压低。
```

### 8. 这个模型能解释哪些现象

| 现象 | 解释 |
|---|---|
| Barrett speedup 接近 | compute scalar 和 RVV 在两边都一起缩放 |
| CopyLayout speedup 只有 3.06x | unit-stride memory 本身的压缩率低于 arithmetic |
| AutoPrecomp speedup 3.77x | indexed gather 能向量化，但不是 7x compute 型收益 |
| ModDown speedup 1.99x | memory + correction + modular chain 混合，低于普通 copy |
| EvalRotate-like speedup 1.99x | 总体被低速 noncompute/mixed 模块限制，不可能由 compute + copy 解释 |
| MatVec-like speedup 4.75x | 反推需要较大 compute-like 占比，说明它没有被 2x 模块主导 |

---

## 第 6 次回答：unit-stride load/store

这一节只分析一个模块：

```text
unit-stride vector load/store
```

对应最干净测试：

```text
fhe_copy_layout
```

### 1. 这个模块实际包含什么

源码核心：

```c
v = vle64(src + i)
vse64(dst + i, v)
```

硬件路径不是一句 “load/store”：

```text
1. vsetvl / loop dispatch
2. unit-stride load 地址生成
3. load request 发给 VLSU / memory path
4. 数据返回并写入 VRF
5. store 从 VRF 读数据
6. unit-stride store 地址生成
7. store request / write data 进入 memory path
```

它不包含：

```text
indexed gather
strided access
modular multiply
mask correction
scratch dependency
```

所以它隔离的是最基础的连续 vector memory throughput。

### 2. Ara 测试数字

`fhe_copy_layout` 参数：

```text
N = 4096
sizePart = 3
sizeComp = 5
total limbs copied = 8
```

总元素：

```text
4096 * 8 = 32768 uint64
```

总显式流量：

```text
load  = 32768 * 8 B = 256 KiB
store = 32768 * 8 B = 256 KiB
total = 512 KiB
```

结果：

| metric | value |
|---|---:|
| scalar cycles | 319835 |
| RVV hw-cycles | 104539 |
| speedup | 3.06x |
| RVV cycles / copied uint64 | 3.19 |
| RVV bytes / cycle | 5.02 B/cycle |

这个 `5.02 B/cycle` 是把 load+store 都算进总流量后的有效吞吐。

### 3. 这个 speedup 说明什么

`fhe_copy_layout` 是连续搬运，理论上是 memory 侧最好处理的一类。它的 RVV speedup 只有：

```text
3.06x
```

而 compute anchor `fhe_barrett` 是：

```text
7.06x
```

所以 unit-stride memory 的向量化收益明显低于 compute。

原因不是它单元素慢。它单元素只有：

```text
3.19 cycles / copied uint64
```

比 Barrett 的：

```text
20.38 cycles / element
```

小很多。

真正的问题是：

```text
copy 每个元素只有 load+store，scalar 本来就短；
RVV 能减少 loop 和指令数，但不能减少必须搬的 512 KiB 数据；
所以 speedup 被 memory traffic 下限限制。
```

### 4. 对 gem5 参数的对应关系

这个模块对应 gem5：

```text
CustomSIMDLdSt.count = 8
SimdUnitStrideLoad
SimdUnitStrideStore
LQEntries = 630
SQEntries = 100
cache line = 128 B
L1D / L2 / L3
prefetcher
O3 latency hiding
```

Ara 暴露的是：

```text
VLSU load path
VLSU store path
VRF load-write / store-read
dispatcher / sequencer
AXI / memory path
```

因此，对于 unit-stride copy：

```text
gem5 强项：
  O3 + 大 LQ/SQ + cache/prefetch + 多 SIMD LD/ST FU

Ara 限制：
  真实 VLSU / VRF / store path 吞吐
```

### 5. 对总问题的贡献

这个模块给总问题提供一个基准：

```text
普通连续 memory 模块的 Ara speedup 约 3.06x。
```

所以后面分析任何 workload：

```text
如果总 speedup >= 3.06x：
  可以由 compute + 普通 memory 混合解释。

如果总 speedup < 3.06x：
  仅有 unit-stride memory 不够解释；
  必须存在 indexed/scratch/mixed-chain 这类更差模块。
```

---

## 第 7 次回答：indexed load / memory gather

这一节只分析：

```text
indexed load from memory
```

对应测试：

```text
fhe_auto_precomp
```

### 1. 指令形态

RVV 核心：

```text
vle32(precomp)       # 连续读 index
vzext                # u32 -> u64
vsll 3               # index -> byte offset
vloxei64(src, off)   # indexed load
vse64(dst)           # 连续写
```

它隔离的是 memory gather，不是寄存器内 shuffle：

```text
是 vloxei64
不是 vrgather
```

### 2. 硬件路径

相对 unit-stride copy，多了这些东西：

```text
1. 连续读取 precomp index
2. index 扩展成 64-bit
3. index 左移成 byte offset
4. VLSU 对每个元素生成非连续地址
5. 发出 indexed load requests
6. 返回数据重新写入向量寄存器
7. 连续 store 到 dst
```

它不包含：

```text
modular multiply
Barrett reduction
mask correction
scratch dependency
```

### 3. Ara 数字

参数：

```text
N = 4096
```

结果：

| metric | value |
|---|---:|
| scalar cycles | 100455 |
| RVV hw-cycles | 26635 |
| speedup | 3.77x |
| RVV cycles / element | 6.50 |

显式数据量：

```text
load precomp index = 4 B / element
load src[idx]      = 8 B / element
store dst          = 8 B / element
total              = 20 B / element
```

有效吞吐：

```text
4096 * 20 B / 26635 cycles = 3.08 B/cycle
```

### 4. 和 unit-stride copy 对比

| 模块 | 测试 | speedup | unit cost | effective traffic |
|---|---|---:|---:|---:|
| unit-stride load/store | `fhe_copy_layout` | 3.06x | 3.19 cyc / copied uint64 | 5.02 B/cycle |
| indexed load + store | `fhe_auto_precomp` | 3.77x | 6.50 cyc / element | 3.08 B/cycle |

两个直接结论：

```text
indexed load 的单位元素成本约是 copy 的 2.04x：
6.50 / 3.19 = 2.04
```

```text
indexed load 的有效 B/cycle 低于 unit-stride copy：
3.08 vs 5.02 B/cycle
```

这说明 `vloxei64` 的地址生成和非连续 request 组织在 Ara 上是可见成本。

### 5. 对 gem5 参数的对应关系

这个模块对应 gem5：

```text
SimdIndexedLoad
SimdUnitStrideStore
CustomSIMDLdSt.count = 8
LQEntries = 630
cache hierarchy
O3 latency hiding
```

Ara 暴露：

```text
indexed address generation
VLSU indexed request issue
非连续 load 返回
VRF writeback
store path
```

### 6. 对总问题的贡献

这个模块给出第二个 memory 基准：

```text
unit-stride memory: 3.06x
indexed memory:     3.77x
```

注意 indexed memory 的 speedup 比 copy 高，不代表 indexed 更便宜。单位成本相反：

```text
copy:    3.19 cyc / copied uint64
indexed: 6.50 cyc / element
```

所以后续看 workload：

```text
看 speedup：
  indexed gather 仍是 3-4x 级模块，不是 7x compute 模块。

看绝对成本：
  indexed gather 比 unit-stride copy 每元素更贵。
```

---

## 第 8 次回答：scratch / multi-buffer traffic

这一节只分析：

```text
scratch / multi-buffer traffic
```

对应测试：

```text
fhe_signed_decomp_direct
```

### 1. 为什么这个测试隔离 scratch traffic

Signed decomposition 的 scalar 和 RVV 数据流不同。

scalar 对单个 coefficient 做 digit loop：

```text
d 留在 scalar register
连续更新 d
写 output
```

RVV 沿 N 维度向量化，digit 之间有状态依赖：

```text
下一轮 digit 需要上一轮更新后的 d
```

当前 RVV 实现把这个跨 digit 状态放到：

```text
scratch0[N]
scratch1[N]
```

所以每轮 digit 都出现：

```text
load scratch
update d
store scratch
load output
add digit
store output
```

这就是 scratch / multi-buffer traffic。

### 2. 指令形态

核心不是 multiply，而是：

```text
vle64(ct)
compare / conditional subtract
shift left
arithmetic shift right
sub
store scratch

digit loop:
  load scratch
  shift / sub / shift
  store scratch
  mask add Q
  load output
  add
  store output
```

它基本不压：

```text
vector multiplier
indexed load
modular reduction
```

它主要压：

```text
unit-stride load/store
scratch read/write
output read-modify-write
shift/mask/control
```

### 3. Ara 数字

参数：

```text
N = 1024
digitsG2 = 4
reps = 16
```

结果：

| metric | value |
|---|---:|
| scalar cycles | 1830980 |
| RVV hw-cycles | 1243144 |
| speedup | 1.47x |

按 output digit element 粗折算：

```text
1024 * 4 * 16 = 65536 digit-elements
1243144 / 65536 = 18.97 cycles / digit-element
```

### 4. 和前两个 memory 模块对比

| 模块 | 测试 | speedup | unit cost |
|---|---|---:|---:|
| unit-stride copy | `fhe_copy_layout` | 3.06x | 3.19 cyc / copied uint64 |
| indexed gather | `fhe_auto_precomp` | 3.77x | 6.50 cyc / element |
| scratch/multi-buffer | `fhe_signed_decomp_direct` | 1.47x | 18.97 cyc / digit-element |

这个模块比 copy 和 indexed gather 都差：

```text
1.47x < 3.06x < 3.77x
```

原因不是单条 shift 很慢，而是 RVV 实现引入了 scalar 没有的 scratch 状态流量。

### 5. 对 gem5 参数的对应关系

这个模块对应 gem5：

```text
SimdShift
SimdAlu
SimdUnitStrideLoad/Store
CustomSIMDLdSt.count = 8
LQEntries = 630
SQEntries = 100
cache hierarchy
O3 latency hiding
```

Ara 暴露：

```text
scratch load/store
output read-modify-write
VRF read/write pressure
digit loop dependency
dispatcher / vsetvl overhead
```

### 6. 对总问题的贡献

这个模块给出低速 memory/control 基准：

```text
scratch / multi-buffer traffic: 1.47x
```

因此如果某个 workload 总 speedup 接近 2x 或低于 2x，它很可能不是普通 copy 或 indexed gather 主导，而是包含这种：

```text
跨 loop 状态
scratch read/write
output accumulation
control dependency
```

SignedDecomp 说明：

```text
gem5 里 shift/logic op latency 低，不等于这个 kernel 在真实 RTL 上便宜；
真实成本落在 scratch/multi-buffer 数据流。
```