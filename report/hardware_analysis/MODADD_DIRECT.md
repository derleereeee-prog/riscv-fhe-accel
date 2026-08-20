# Ara2 Benchmark 分析 6：ModAdd / ModSub Direct

日期：2026-07-10

本文分析第六个测试：

```text
fhe_modadd_direct
```

这个测试是一个 elementwise modular add/sub 对照组。它不代表复杂 keyswitch，但它很重要，因为它帮助我们判断：

> 对于最简单的逐元素模加/模减，Ara2 上 RVV 能带来多少收益，以及这类收益是否值得作为后续硬件扩展主线。

## 1. 这个测试测了什么

Ara 入口：

```text
external_repos/ara/apps/fhe_modadd_direct/main.c
external_repos/ara/apps/fhe_modadd_direct/kernel/modadd_direct.c
pmul/modadd_rvv.c
```

当前有效结果来自轻量配置：

```text
N = 1024
reps = 8
q = 2013265921
VLEN = 512
config = 2_lanes_512
```

每一轮执行：

```text
modadd(a, b, add_out)
modsub(a, b, sub_out)
```

因此总 modular element 操作数为：

```text
2 * N * reps = 2 * 1024 * 8 = 16384
```

RVV 版本直接调用已有软件工作中的：

```text
modadd_rvv_u64
modsub_rvv_u64
```

其中 `modadd_rvv_u64` 的核心是：

```text
vle64(a)
vle64(b)
vadd
vsub(q)
vminu
vse64(out)
```

`modsub_rvv_u64` 的核心是：

```text
vle64(a)
vle64(b)
vsub
vadd(q)
vminu
vse64(out)
```

它没有 multiply，没有 gather，没有 permutation，也没有 Barrett reduction。

## 2. Ara RTL 结果

日志：

```text
hardware_baseline/logs/ara_small_light_20260709_224718/run_fhe_modadd_direct.log
```

结果：

| 项目 | cycles |
|---|---:|
| scalar-sw-cycles | 381490 |
| sw-cycles | 72273 |
| hw-cycles | 72206 |

按 modular add/sub element 折算：

| 项目 | cycles / modular op |
|---|---:|
| scalar | 23.28 |
| RVV | 4.41 |

Ara 上 RVV 相对 scalar 的加速约为：

```text
381490 / 72273 = 5.28x
```

这个结果说明：对于规则、连续、逐元素的模加/模减，RVV 的基本向量化收益是明确存在的。

但这个收益不能被过度解释。因为这个测试非常干净：

- 连续 load；
- 连续 store；
- 每个元素只有少量整数指令；
- 没有跨元素依赖；
- 没有复杂地址生成；
- 没有对象构造和上层 dataflow。

所以它更像是一个 RVV elementwise lower bound / sanity check，而不是完整 FHE workload 的代表。

## 3. 和 gem5 / 软件结果怎么对照

之前 gem5 软件工作里，EvalAdd 已经被验证过：它本质上就是逐 tower 的 elementwise modular add。

已有结果中，EvalAdd 的几个版本大致表现为：

```text
pure scalar:      740685 cycles
auto-vectorized:  157704 cycles
hand RVV:         159301 cycles
```

这个结论很关键：

> EvalAdd 这种规则 elementwise kernel，编译器自动向量化已经能做到接近手写 RVV。

因此，`fhe_modadd_direct` 在 Ara 上跑出 5.28x scalar speedup，并不意味着它是最值得做硬件扩展的对象。它更多说明：

- RVV 对这种简单连续 elementwise 操作已经很有效；
- 这类 kernel 的优化空间主要来自已有 vector datapath；
- 如果软件层允许 auto-vectorization，手写 RVV 的额外收益可能很小。

换句话说，ModAdd/ModSub 是必要 baseline，但不是最有说服力的 ISA extension 目标。

## 4. 它在 CKKS / FHE 结构里的位置

ModAdd / ModSub 在 FHE 里出现得非常频繁：

- EvalAdd；
- ciphertext component accumulation；
- keyswitch 中间结果累加；
- moddown 或 basis-switch 过程中的 correction；
- NTT butterfly 内部的加减。

但它们在不同场景里的重要性不同。

单独的 EvalAdd 很简单：

```text
for each tower:
  for each coefficient:
    c[i] = a[i] + b[i] mod q
```

这种结构对 RVV 很友好，也很容易被编译器识别。

而在 keyswitch 或 NTT 里，add/sub 往往和其他操作绑定：

```text
add/sub + multiply
add/sub + reduce
add/sub + layout movement
add/sub + NTT butterfly dependency
```

所以真正值得关注的不是孤立 ModAdd 本身，而是它和更重操作组合后是否成为长链条的一部分。

## 5. 放到 RVV 硬件架构里看

从 Ara2 角度看，这个 kernel 主要压力在：

- VLSU unit-stride load/store；
- lane integer add/sub/min；
- vector register file 带宽；
- `vsetvl` 和短循环调度开销。

它几乎不使用：

- vector multiplier；
- SLDU / permutation network；
- indexed load；
- mask-heavy control；
- long-latency reduction datapath。

因此它的硬件分类更接近：

> memory + simple ALU elementwise bound。

如果数据都在近端 memory / cache 中，这类 kernel 应该能接近 RVV 的基本吞吐；如果数据规模继续放大，它更容易受到 memory bandwidth 约束，而不是算术单元约束。

这也解释了为什么它对硬件扩展的启发有限：已有 RVV 对它的表达已经足够直接，没有明显“RVV 表达不出来”的操作。

## 6. 对硬件扩展的启发

`fhe_modadd_direct` 的主要作用是作为对照组，而不是提出新扩展。

它告诉我们：

- 如果一个 kernel 只是连续 load/store + 简单逐元素 add/sub，那么 RVV baseline 已经很自然；
- 这类操作可以作为后续 workload 分析里的“低复杂度背景成本”；
- 如果某个复杂 workload 很慢，但内部主要是 ModAdd/ModSub，那么优先应检查 memory traffic 和 data layout，而不是急着定义新 arithmetic 指令；
- 真正有扩展价值的地方，应该比 ModAdd/ModSub 更复杂，例如 modular multiply/reduce、moddown 组合链、basis switching、permutation/gather。

所以后续写架构动机时，ModAdd/ModSub 应该被用来说明：

> 不是所有 FHE kernel 都需要新硬件；简单 elementwise 部分 RVV 已经能覆盖。我们要找的是 RVV 覆盖得不够自然、或者组合后成本仍然很高的部分。

## 7. 当前结论

`fhe_modadd_direct` 是一个必要但不应过度强调的 baseline。

结论如下：

- Ara 上 RVV 相对 scalar 约 5.28x；
- 它验证了简单 elementwise modular add/sub 在 Ara RVV 上可以有效加速；
- gem5 软件结果也说明 EvalAdd 这类规则操作已经容易被自动向量化；
- 因此它不适合作为后续 ISA extension 的主目标；
- 它更适合作为 memory/simple-ALU 对照组，用来和 Barrett、ModDown、copy/layout、permutation/gather 类测试区分。

后续分析复杂 workload 时，如果某段成本主要来自 ModAdd/ModSub，需要优先判断它是不是 data movement 问题，而不是把它直接归因于 arithmetic 指令不足。
