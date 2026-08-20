# Ara2 Benchmark 分析 1：Barrett 模乘

日期：2026-07-10

本文只分析一个测试：

```text
fhe_barrett
```

它是后续逐项分析的第一项，目的不是重新证明软件加速结论，而是把一个最基础的 RVV/FHE kernel 放到 Ara RTL、gem5、FHE 结构和 RVV 硬件结构之间对齐。

## 1. 这个测试测了什么

Ara 入口：

```text
external_repos/ara/apps/fhe_barrett/main.c
external_repos/ara/apps/fhe_barrett/kernel/barrett.c
external_repos/ara/apps/fhe_barrett/script/gen_data.py
```

输入参数：

```text
N = 4096
q = 1125899906842597    # q ~ 50 bit
VLEN = 512
config = 2_lanes_512
```

程序结构：

1. 对 `vec_a[i] * vec_b[i] mod q` 做标量 Barrett，得到 `res_s`；
2. 对同一批数据做 RVV Barrett，得到 `res_v`；
3. 比较 `res_s` 和 `res_v`；
4. 打印：
   - `[scalar-sw-cycles]`
   - `[sw-cycles]`
   - `[hw-cycles]`

RVV kernel 是 unit-stride 的逐元素模乘：

```text
load a
load b
vmulhu / vmul
shift/or
vmulhu / vmul
shift/or
vmul q_est * q
sub
compare + masked sub
compare + masked sub
store result
```

也就是说，这个测试主要压的是：

- vector integer multiply / high multiply；
- vector shift / logic；
- mask compare + masked subtract；
- unit-stride vector load/store。

它基本不压：

- slide / permutation；
- indexed gather/scatter；
- complex layout transform。

## 2. Ara RTL 结果

日志：

```text
hardware_baseline/logs/ara_small_20260709_213648/run_fhe_barrett.log
```

结果：

| 项目 | cycles |
|---|---:|
| scalar-sw-cycles | 588915 |
| sw-cycles | 83548 |
| hw-cycles | 83457 |

按 `N=4096` 折算：

| 项目 | cycles / element |
|---|---:|
| scalar | 143.8 |
| RVV | 20.4 |

Ara 上这个 standalone Barrett 的 RVV 相对标量加速约：

```text
588915 / 83548 = 7.05x
```

`sw-cycles=83548` 和 `hw-cycles=83457` 非常接近，说明这次 timer 口径是稳定的；后续分析用 `hw-cycles` 即可。

## 3. gem5 对照

gem5 旧结果：

```text
results/pre_extension_baseline_2026_07/logs/barrett.log
```

对应项：

```text
bench_barrett: VLEN=512 BENCH_REPS=5
N=4096, q~50bit
scalar = 121447
rvv    = 18482
speedup = 6.5x
```

按元素折算：

| 平台 | scalar cyc/e | RVV cyc/e | speedup |
|---|---:|---:|---:|
| gem5 | 29.7 | 4.5 | 6.5x |
| Ara RTL | 143.8 | 20.4 | 7.05x |

这里不能直接说 Ara 比 gem5 慢 4.5 倍，因为两边模型不同：

- gem5 是抽象 O3 + 抽象 RVV FU timing；
- Ara 是 CVA6 + Ara vector coprocessor 的 RTL；
- gem5 的 `bench_barrett` 是 best-of-5；
- Ara 的 `fhe_barrett` 是 bare-metal 单次测试；
- Ara 会体现更多真实向量系统成本，例如 dispatcher、sequencer、VRF 访问、lane 执行、VLSU、writeback。

但是两边有一个一致结论：

> Barrett 模乘是一个 RVV 能稳定加速的 arithmetic-heavy kernel。

## 4. 它在 CKKS / FHE 结构里的位置

Barrett 模乘不是一个端到端 workload，但它是多个 workload 的底层原语。

在 CKKS 里，它主要出现在：

- `EvalMult(ct, pt)` 的 NTT 域 pointwise multiply；
- `EvalMult(ct, ct)` 的 pointwise multiply；
- keyswitch 中 digit 与 key 的乘加；
- `ApproxModDown` / basis conversion 里的模乘步骤。

在 TFHE 里，它主要出现在：

- blind rotation / external product 的 NTT 域逐元素乘；
- CMUX / accumulator 更新中的 polynomial multiplication；
- batched PBS 里重复出现的大量 ModMul。

所以 Barrett 的意义是：

> 它不是最复杂的算法创新点，但它是 FHE 热路径里最基础、最稳定、最可复用的 vector arithmetic kernel。

这也是为什么软件阶段的报告一直把 Barrett 和 NTT 放在一起看：`EvalMult`、`EvalRotate`、MatVec、TFHE bootstrap 的收益都部分依赖它。

## 5. 放到 RVV 硬件架构里看

这段 Barrett kernel 在软件上看只是一个逐元素循环，但放到 RVV 硬件里，它的含义更具体：它不是“一个乘法”，而是一串固定的 vector arithmetic reduction sequence。每处理一批 `vl` 个元素，程序要做：

```text
vle64(a)
vle64(b)
vmulhu.vv / vmul.vv        # 128-bit product 的 high/low half
vsrl / vsll / vor          # 取 Barrett x1
vmulhu.vv / vmul.vv        # x1 * mu
vsrl / vsll / vor          # 得到 q_est
vmul.vv                    # q_est * q
vsub                       # lo - q_est*q
vmsgeu + masked vsub       # conditional subtract q
vmsgeu + masked vsub       # 第二次 correction
vse64(out)
```

所以它在 Ara2 里的压力首先落在每个 vector lane 内部，而不是 lane 之间的数据交换。原因是 `a[i]` 和 `b[i]` 的计算完全独立，`out[i]` 只依赖同一个下标的两个输入，没有跨元素依赖。对 RVV 来说，这是一类最规整的 kernel：unit-stride load，lane-local compute，unit-stride store。

对应到 Ara2 微架构，主要会消耗这些资源：

- VLSU 负责 `a`、`b`、`out` 的连续访存；
- VRF 需要反复读写 `a`、`b`、`mu`、`q`、中间 `lo/hi/q_est/res`；
- lane 内 integer datapath 执行 `vmul`、`vmulhu`、shift、or、sub；
- mask 逻辑执行 `vmsgeu` 和 masked subtract；
- dispatcher / sequencer 负责把这串 vector 指令按顺序送进 Ara。

它不主要消耗这些资源：

- SLDU；
- permutation；
- gather/scatter；
- reshuffle。

这个区分很重要。假如一个 benchmark 的时间主要来自 permutation / gather / layout transform，那么扩展方向可能应该是更强的 shuffle、indexed load/store、layout engine，或者改数据布局。但 Barrett 不是这样。Barrett 的瓶颈更接近“每个元素要走一串很长的模乘/模约减微操作”，也就是 lane-local arithmetic sequence 太长。

这解释了为什么 Ara 和 gem5 的绝对 cycle 不一致，但结论仍然能对上：两边的 multiplier latency、pipeline、VRF 读写、issue/dispatch 细节不同，所以 cycles/element 不一样；但两边都看到手写 RVV 能稳定得到约 6.5x 到 7x 的加速，因为这个 kernel 的并行结构本身非常适合 RVV。也就是说，这个测试证明的是“Barrett 适合放在 RVV lane 上做”，而不是证明某个具体 cycle 数可以从 gem5 精确映射到 Ara。

因此，Barrett 对后续硬件扩展的含义是比较清楚的：

1. 如果目标是提高 Barrett，本质上要减少 per element 的 multiply/reduction 指令序列。
2. 可能的硬件落点在 lane 内 arithmetic datapath，而不是 VLSU 或 SLDU。
3. 一个 RVV-based extension 可以考虑做成“模乘/模约减辅助”，让现有 vector lane 更快完成 FHE 常见的 modular multiply，而不是在 core 外面挂一个完全独立的大块 FHE accelerator。
4. 但面积收益比必须谨慎：Barrett 本身已经能被 RVV 很好地吃掉，Ara 上已有约 7x scalar speedup；硬件再加速 Barrett，必须证明端到端里 Barrett 占比足够高，或者它在 `moddown`、`poly_mac`、`keyswitch` 这类复合路径中反复出现到足以摊销硬件成本。

## 6. 初步 bound 判断

`fhe_barrett` 更像是 arithmetic-bound，而不是 memory-bound。这个判断不是只看直觉，而是来自每个元素的工作量和数据量之间的比例。

每个元素的显式数据搬运大致是：

```text
load a[i]      8 bytes
load b[i]      8 bytes
store out[i]   8 bytes
----------------------
合计约 24 bytes / element
```

而每个元素的计算不是一次普通乘法结束，而是包括：

- `a*b` 的 low/high 两部分；
- `x1*mu` 的 low/high 两部分；
- `q_est*q`；
- 多次 shift/or；
- 两次 conditional subtract。

也就是说，访存量是低而规整的，计算链却比较长。更关键的是，这些 load/store 都是 unit-stride，Ara 的 VLSU 不需要处理 gather/scatter，也不需要复杂地址生成；数据一旦进入 VRF，后面主要是在 lane 内反复做 multiply、shift、sub、compare。这个结构和 `copy_layout` 这种纯搬运型测试完全不同。

从 roofline 的语言说，Barrett 的 operational intensity 比单纯 copy 高很多。它每搬 24 bytes，要执行一串 vector arithmetic；而 copy/layout 每搬同样数量的数据，几乎没有可观的计算。因此，如果 Barrett 变慢，优先怀疑的是 vector arithmetic pipeline、VRF operand traffic、instruction sequence length，而不是 DRAM bandwidth。

对照 Ara 已有结果：

| app | hw-cycles |
|---|---:|
| `fhe_auto_precomp` | 26635 |
| `fhe_barrett` | 83457 |
| `fhe_ntt_bfly` | 83467 |
| `fhe_copy_layout` | 104539 |
| `fhe_moddown_step` | 753307 |

这个表不能简单按 cycles 大小下结论，因为每个 app 的内部工作量不同。但它至少给出一个结构性信号：

- `fhe_barrett` 和 `fhe_ntt_bfly` 同量级，说明基础 arithmetic kernel 在 Ara 上的成本并不低；
- `fhe_copy_layout` 比 Barrett 更高，说明实际 FHE 里 data movement / layout 也可能成为同等甚至更重的问题；
- `fhe_moddown_step` 远高于 Barrett，说明复合算子里不只是“一个 Barrett kernel”，还包含多 limb、多 basis、多轮搬运和累加。

所以对架构师来说，Barrett 的 bound 判断应该这样理解：

1. 单独 Barrett 是 arithmetic-side baseline：它告诉我们 lane-local modular arithmetic 在当前 Ara 上大概是什么成本。
2. 它不是 memory/layout 问题的代表：不能用 Barrett 的 7x 加速去推断 `copy_layout`、automorphism、basis packing 也会同样受益。
3. 它也不能单独决定 ISA 扩展方向：如果端到端里多数时间在 `moddown` 或 keyswitch dataflow，那么只加速 Barrett 指令可能收益有限。
4. 但它仍然是必要证据：如果连 Barrett 这种最规整的 arithmetic kernel 都不能在 RVV lane 上稳定获益，那么 RVV-based FHE extension 的基础就不成立。现在 Ara 和 gem5 都说明它能稳定获益，因此 arithmetic-side extension 是可以继续讨论的。

因此本节的结论不是“马上做 Barrett 指令”，而是：

> Barrett 证明了 FHE 的核心模乘工作天然适合 RVV lane-local arithmetic；下一步要判断的是，这条 arithmetic 路径在完整 CKKS/TFHE workload 中占多少，以及和 data-movement / permutation / moddown 相比，哪一个方向更值得花硬件面积。

## 7. 对后续 ISA / 硬件扩展的启发

Barrett 给出的扩展方向是：

```text
RVV lane-local modular multiply / modular reduction assist
```

可能收益来源：

- 减少 `vmulhu + vmul + shift/or + vmul + sub + mask-sub` 的长指令链；
- 降低 vector register operand traffic；
- 降低 mask compare / masked subtract 的数量；
- 让模乘结果更接近一条或少数几条 vector micro-op。

但目前还不能立刻说“应该做 Barrett 指令”。

原因：

- gem5 和 Ara 都说明 Barrett 已经能被 RVV 稳定加速；
- 它的进一步优化收益必须乘上端到端占比；
- 如果端到端瓶颈转移到 `moddown`、layout movement、keyswitch dataflow，单纯优化 Barrett 可能不够。

所以当前结论是：

> Barrett 是 RVV-based extension 的合理候选之一，但不是唯一候选。它更适合作为 arithmetic-side baseline，用来和后续 data-movement / permutation / moddown 类测试做对照。

## 8. 当前结论

第一项分析的结论：

1. `fhe_barrett` 是正确的基础 benchmark，测试对象清楚，结果稳定。
2. Ara 和 gem5 在绝对 cycle 上不能直接对齐，但在“Barrett 能被 RVV 稳定加速”这一点上是一致的。
3. 从 FHE 结构看，Barrett 是 CKKS/TFHE 热路径的共享底层原语。
4. 从 RVV 硬件看，它主要压 lane-local arithmetic 和 unit-stride memory，不压 permutation。
5. 后续硬件扩展如果从 arithmetic 入手，Barrett/modmul assist 是自然方向；但是否值得做，要继续结合 `moddown`、`poly_mac`、`EvalMult` 和完整 workload 的占比判断。
