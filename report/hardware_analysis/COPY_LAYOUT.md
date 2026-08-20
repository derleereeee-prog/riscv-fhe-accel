# Ara2 Benchmark 分析 4：Copy / Layout Movement

日期：2026-07-10

本文分析第四个测试：

```text
fhe_copy_layout
```

它不是一个算术 kernel，而是一个纯 data movement / layout assembly 测试。它的意义在于回答一个很直接的问题：

> 在 Ara2 上，即使没有模乘、NTT、gather，只做连续多项式 limb 拷贝和 layout 拼接，成本有多大？

这个问题对 CKKS keyswitch 很重要，因为软件 profile 已经多次显示：EvalRotate / keyswitch 中有大量时间不在 NTT、Barrett、Automorphism 这些叶子算子里，而是在 DCRTPoly 对象组装、临时对象、basis/layout 搬运上。

## 1. 这个测试测了什么

Ara 入口：

```text
external_repos/ara/apps/fhe_copy_layout/main.c
external_repos/ara/apps/fhe_copy_layout/kernel/copy_layout.c
```

输入参数：

```text
N = 4096
sizePart = 3
sizeComp = 5
sizeExt = 8
VLEN = 512
config = 2_lanes_512
```

程序构造了两组 limb/tower 数据：

```text
part[3][4096]
comp[5][4096]
```

然后把它们拼成一个扩展布局：

```text
out[0..2] = part[0..2]
out[3..7] = comp[0..4]
```

也就是：

```text
copy 3 个 part limb
copy 5 个 comp limb
合计 copy 8 个 limb
每个 limb 有 N=4096 个 uint64
```

RVV kernel 只做连续 load/store：

```text
vle64(src)
vse64(dst)
```

没有：

- modular multiply；
- modular reduction；
- add/sub；
- indexed gather；
- permutation；
- mask correction。

所以这是一个非常干净的 bulk movement baseline。

## 2. Ara RTL 结果

日志：

```text
hardware_baseline/logs/ara_small_20260709_213648/run_fhe_copy_layout.log
```

结果：

| 项目 | cycles |
|---|---:|
| scalar-sw-cycles | 319835 |
| sw-cycles | 104658 |
| hw-cycles | 104539 |

总共拷贝元素数：

```text
8 * 4096 = 32768 uint64
```

按元素折算：

| 项目 | cycles / copied uint64 |
|---|---:|
| scalar | 9.76 |
| RVV | 3.19 |

Ara 上这个 copy/layout 的 RVV 相对 scalar 加速约：

```text
319835 / 104658 = 3.06x
```

按数据量看，显式搬运量是：

```text
read  32768 * 8 bytes = 256 KB
write 32768 * 8 bytes = 256 KB
total                 = 512 KB
```

也就是说，`104539` cycles 对应的是一次 512 KB 的连续读写搬运。

## 3. 和 gem5 / 软件结果怎么对照

gem5 里没有一个完全同名的 `copy_layout` microbench。它对应的是软件 profile 里那些没有落到叶子算子计数器里的 dataflow / object / copy 开销。

已有 key switch profile 中，EvalRotate 的非叶子开销非常大：

```text
Other / unaccounted: 3,188,622 cycles, 45.3%
```

后续调研把它拆成几类：

| 来源 | 估算周期 | 占 EvalRotate |
|---|---:|---:|
| FastKSCoreExt 非叶子部分 | ~1,376,000 | 19.6% |
| PrecomputeCore 非叶子部分 | ~1,347,000 | 19.1% |
| DCRTPoly 构造/析构等 | ~466,000 | 6.6% |

这里需要小心：`fhe_copy_layout` 不等价于 OpenFHE 的全部 “Other”。

OpenFHE 里的开销还包含：

- 临时 `PolyImpl` 对象构造；
- `auto tmp(*this)` 复制构造；
- malloc/free；
- `SetElementAtIndex(const&)` 深拷贝；
- `Clone()`；
- C++ 对象生命周期；
- basis extension 过程中的布局组装。

Ara 的 `fhe_copy_layout` 只抽取其中最纯的一部分：

> 多个 limb 的连续 bulk copy / layout assembly。

所以它不能直接解释全部 45.3%，但它能证明：即使把 C++ 对象开销去掉，只保留连续搬运本身，Ara RTL 上也不是免费。

## 4. 它在 CKKS / FHE 结构里的位置

这个测试主要对应 CKKS keyswitch / EvalRotate 中的数据布局问题。

在 CKKS hybrid keyswitch 里，经常需要把多项式 limb 在不同表示之间搬动：

- 从原 ciphertext 中取出部分 Q limbs；
- 构造 `partsCt`；
- Clone 后做 INTT；
- 扩展到 QP / QlP basis；
- 把 Q 部分和 P 部分重新拼成 `partsCtExt`；
- 在 FastKSCoreExt 里不断产生临时 Poly / DCRTPoly 对象。

这些操作不是 FHE 数学上的核心模乘，但它们是软件数据结构和 RNS/basis layout 带来的真实成本。

这也是为什么之前软件报告里反复强调：

> EvalRotate 的瓶颈不能只看 NTT、Barrett、Automorphism。keyswitch dataflow 和 DCRTPoly copy/layout 本身就是大头。

`fhe_copy_layout` 就是为了在 Ara 上给这类问题建立一个最小硬件基线。

## 5. 放到 RVV 硬件架构里看

从 Ara2 角度看，`fhe_copy_layout` 是最干净的 VLSU throughput 测试之一。

每个 vector chunk 做：

```text
vsetvl
vle64
vse64
```

主要压力落在：

- VLSU 的 unit-stride load；
- VLSU 的 unit-stride store；
- VRF 作为 load 到 store 的中转；
- memory / cache / SRAM bandwidth；
- dispatcher/sequencer 对大量简单 vector memory 指令的调度。

它基本不消耗：

- lane integer multiplier；
- modular reduction datapath；
- mask unit；
- SLDU；
- indexed gather address generation。

这和 `fhe_auto_precomp` 不同：

- `fhe_auto_precomp` 是 indexed load + sequential store；
- `fhe_copy_layout` 是 sequential load + sequential store。

如果连 `fhe_copy_layout` 这种 unit-stride 搬运都需要 `104539` cycles，那么说明 data movement 在 Ara RTL 上不是可以忽略的背景噪声。它已经和 Barrett / NTT butterfly 处在同一个数量级，甚至更高。

对照当前已分析的基础测试：

| app | 类型 | RVV hw-cycles |
|---|---|---:|
| `fhe_auto_precomp` | indexed gather + store | 26635 |
| `fhe_barrett` | modular arithmetic | 83457 |
| `fhe_ntt_bfly` | butterfly arithmetic | 83467 |
| `fhe_copy_layout` | bulk layout copy | 104539 |

这个表说明：不是只有复杂算术才贵。纯 layout movement 在 Ara 上也可以比单个 arithmetic microkernel 更贵。

## 6. 初步 bound 判断

`fhe_copy_layout` 是 memory-bound / bandwidth-bound。

每个 copied uint64 的操作是：

```text
load  8 bytes
store 8 bytes
```

没有可观的算术。每个元素约 16 bytes 的显式搬运，RVV 结果是：

```text
104539 cycles / 32768 elements = 3.19 cycles/element
```

从 roofline 角度看，它的 operational intensity 接近 0。性能上限主要由：

- unit-stride load/store 吞吐；
- memory subsystem；
- vector load/store issue；
- VRF read/write bandwidth；
- cache line fill/writeback；
- 是否能连续 stream。

它的 RVV speedup 约 3.06x，低于 Barrett 的 7.05x。原因也很自然：

- Barrett 的 scalar 每元素有很长的 arithmetic chain，RVV 可以大幅压缩；
- copy 的 scalar 本来就是简单 load/store loop，编译器/硬件流水已经容易做得不差；
- RVV 只能提高搬运吞吐，但不能减少必须搬的字节数。

所以这个测试给出的 bound 结论很明确：

> 对 copy/layout 这类 workload，RVV 能提高吞吐，但收益受“必须搬多少数据”限制。要进一步提升，单纯加 arithmetic 指令没有意义；更有效的方向是减少搬运次数、改变数据结构、做 view/alias、预分配 scratch，或者提高 memory/layout engine 能力。

## 7. 对后续 ISA / 硬件扩展的启发

`fhe_copy_layout` 给出的硬件启发和 Barrett 完全不同。

Barrett 指向：

```text
lane-local modular multiply / modular reduction assist
```

Copy/layout 指向：

```text
data movement / layout assembly / bulk copy reduction
```

但这里要分清两种路线。

第一种是硬件路线：

- 更高吞吐的 vector load/store；
- 更好的 stream copy；
- 更强的 layout gather/scatter；
- 可能的 DMA / scratchpad / layout engine；
- 对 RNS limb packing/unpacking 的批量搬运支持。

第二种是软件/数据结构路线：

- 避免深拷贝；
- 用 view / alias 表示 DCRTPoly limb；
- 预分配 scratch；
- fuse poly MAC，减少临时对象；
- 把 `copy + compute` 合并，避免单独 materialize 中间布局。

当前更有说服力的其实是第二种路线。原因是 OpenFHE profile 中的 copy/layout 大头并不只是硬件搬运慢，而是 C++ 对象模型导致太多不必要 materialization。如果能从软件数据流上少搬一次 32KB 多项式，比单纯让一次 copy 快一点更有价值。

因此，对 ISA / 硬件扩展来说，`fhe_copy_layout` 的结论不是“马上做 copy 指令”，而是：

> 如果后续 workload 证明 layout movement 长期占大头，可以考虑 data-movement 支持；但第一步应当先确认哪些搬运是数学必须的，哪些是 OpenFHE 数据结构造成的可消除搬运。

## 8. 和前三个测试的关系

前四个基础测试现在形成了一个更完整的分类：

| app | 类型 | 主要压力 | RVV unit cost |
|---|---|---|---:|
| `fhe_barrett` | arithmetic reduction | lane multiply/reduction | 20.4 cyc/element |
| `fhe_ntt_bfly` | transform arithmetic | multiply + add/sub + stores | 20.4 cyc/pair |
| `fhe_auto_precomp` | indexed data movement | VLSU indexed gather | 6.5 cyc/element |
| `fhe_copy_layout` | bulk data movement | unit-stride load/store | 3.19 cyc/copied uint64 |

这组对照支持一个很重要的项目判断：

> FHE on RVV 不是单一瓶颈。arithmetic、indexed gather、bulk layout movement 都各自有成本。后续硬件扩展要先看完整 workload 里哪一类成本占比最大。

尤其是 `fhe_copy_layout` 的 absolute cycles 高于 Barrett / NTT butterfly，这提醒我们：

> 不要因为 modular arithmetic 容易定义成 ISA 扩展，就忽略 data movement。EvalRotate / keyswitch 的真实瓶颈可能更接近 dataflow 和 layout。

## 9. 当前结论

第四项分析的结论：

1. `fhe_copy_layout` 是纯 bulk layout movement baseline，主要测 unit-stride load/store。
2. Ara 上 RVV 相对 scalar 加速约 3.06x，但绝对成本达到 `104539` cycles，高于单独 Barrett / NTT butterfly。
3. 它说明 data movement 在 Ara RTL 上不是背景噪声，而是可能和 arithmetic 同量级甚至更重。
4. 它和 OpenFHE EvalRotate 中的 copy/object overhead 有结构对应，但不能等价为全部 45.3% “Other”。
5. 后续扩展方向不能只盯 modular arithmetic；必须继续分析 `moddown_step`、`fastks_inner`、`evalrotate_like`，判断 dataflow/layout 是否才是更值得动硬件或重写软件结构的部分。
