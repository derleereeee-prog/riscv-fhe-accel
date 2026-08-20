# Ara2 Benchmark 分析 9：FastKSCoreExt Inner Synthetic

日期：2026-07-10

本文分析第九个测试：

```text
fhe_fastks_inner
```

这个测试对应 CKKS keyswitch 里的 `EvalFastKeySwitchCoreExt` 内积结构。它不是完整 keyswitch，也不是完整模乘累加；它是一个 synthetic inner-loop，用来观察：

> 如果把 digit polynomial 和 switching key polynomial 的乘加写成直接的向量内积数据流，Ara2 上大概是什么性质。

这份报告必须先强调一个限制：当前 `fhe_fastks_inner` 使用的是普通整数 `vmacc`，没有 Barrett reduction，也没有模 q correction。因此它不能替代真正的 `poly_mac_rvv` / modular MAC 结论。它的价值主要是看 fused accumulation 的结构，而不是看 FHE 模乘的完整成本。

## 1. 这个测试测了什么

Ara 入口：

```text
external_repos/ara/apps/fhe_fastks_inner/main.c
external_repos/ara/apps/fhe_fastks_inner/kernel/fastks_inner.c
```

当前有效结果来自 smoke 配置：

```text
N = 256
digits = 1
towers = 2
VLEN = 512
config = 2_lanes_512
```

数据结构是：

```text
digits[digits][towers][N]
av[digits][towers][N]
bv[digits][towers][N]
out0[towers][N]
out1[towers][N]
```

核心计算是：

```text
out0[t][i] += digits[d][t][i] * bv[d][t][i]
out1[t][i] += digits[d][t][i] * av[d][t][i]
```

RVV 版本先把 `out0/out1` 清零，然后对每个 digit/tower 做：

```text
vle64(digits)
vle64(av)
vle64(bv)
vle64(out0)
vle64(out1)
vmacc(out0, digits, bv)
vmacc(out1, digits, av)
vse64(out0)
vse64(out1)
```

这里的关键是 `vmacc`：

```text
vo0 = vmacc(vo0, vc, vb)
vo1 = vmacc(vo1, vc, va)
```

它是普通 64-bit integer multiply-accumulate，不是 modular multiply-accumulate。

## 2. Ara RTL 结果

日志：

```text
hardware_baseline/logs/ara_small_smoke_20260709_235136/run_fhe_fastks_inner.log
```

结果：

| 项目 | cycles |
|---|---:|
| scalar-sw-cycles | 34419 |
| sw-cycles | 5690 |
| hw-cycles | 5561 |

Ara 上 RVV 相对 scalar 的加速约为：

```text
34419 / 5690 = 6.05x
```

有效 `(digit, tower, coefficient)` 数量为：

```text
1 * 2 * 256 = 512
```

每个位置做两个 multiply-accumulate：

```text
out0 += c * bv
out1 += c * av
```

所以总 MAC 数量为：

```text
512 * 2 = 1024
```

按 MAC 折算：

| 项目 | cycles / MAC |
|---|---:|
| scalar | 33.61 |
| RVV | 5.44 |

这个结果说明：在没有 modular reduction 的情况下，Ara2 对连续数组上的 fused multiply-accumulate 能给出比较明确的 RVV 收益。

但这个数字不能直接外推完整 FastKSCoreExt。因为真实 CKKS keyswitch 里不是普通整数 MAC，而是：

```text
acc = acc + digit * key mod q
```

其中 `digit * key` 需要 Barrett 或类似 modular reduction。

## 3. 和 gem5 / 软件结果怎么对照

gem5 / 软件 profile 里，EvalRotate 的 keyswitch 热点已经拆得比较清楚：

```text
FastKSCoreExt total        : 2,063,027 cycles, 29.3%
copy/loop overhead est.    : 1,376,136 cycles, 19.6%
```

之前的软件分析指出，FastKSCoreExt 的一个核心问题不是数学公式本身，而是 OpenFHE 当前表达方式导致大量临时对象：

```cpp
cTilda0.SetElementAtIndex(i, cTilda0.GetElementAtIndex(i) + cji * bji);
```

展开后会发生：

- `cji * bji` 内部构造临时 `PolyImpl`；
- `cTilda + temp` 又构造一个临时 `PolyImpl`；
- 每个 `PolyImpl` 是 N=4096 的 64-bit 多项式，约 32KB；
- 内层循环会反复 malloc/free/memcpy。

所以之前的结论是：

> FastKSCoreExt 里有一大块开销来自临时对象和数据搬运，如果能把 `acc += digit * key` 融合成单遍 MAC，就可能明显降低 EvalRotate 成本。

`fhe_fastks_inner` 正是沿着这个方向做的最小 synthetic 测试：它绕开 OpenFHE 对象接口，直接在 raw arrays 上执行 fused inner loop。

不过它和真正软件方案还有一个重要差距：

- 之前软件里准备的 `poly_mac_rvv.c` 是 `Barrett multiply + modular add`；
- 当前 Ara `fastks_inner` 是普通 `vmacc`；
- 因此 Ara 结果只能说明 fused dataflow 的潜力，不能说明完整 modular MAC 的最终性能。

完整 modular MAC 的硬件结论应该看后续 `fhe_poly_mac_direct`。

## 4. 它在 CKKS / FHE 结构里的位置

CKKS EvalRotate 可以粗略写成：

```text
Automorphism
EvalKeySwitchPrecomputeCore
EvalFastKeySwitchCoreExt
ApproxModDown
```

其中 `EvalFastKeySwitchCoreExt` 的核心数学结构是：

```text
for digit:
  for tower:
    cTilda0[t] += digit[t] * key_b[t]
    cTilda1[t] += digit[t] * key_a[t]
```

也就是典型的 polynomial multiply-accumulate。

在 OpenFHE 当前实现里，这个结构被 C++ 多项式对象的 `operator*` 和 `operator+` 包起来，导致大量临时对象。对软件优化来说，最自然的方向就是把它改成：

```text
for tower:
  raw pointer acc
  raw pointer digit
  raw pointer key
  fused modular MAC
```

`fhe_fastks_inner` 对应的正是这个重写方向的内层形态。

从研究叙事上，它比 `fhe_modadd_direct` 更重要，因为它直接落在 EvalRotate / keyswitch 的大头路径上。但它当前又比 `fhe_moddown_step` 更不完整，因为缺少 modular reduction。

## 5. 放到 RVV 硬件架构里看

从 Ara2 角度看，`fhe_fastks_inner` 是一个规则、连续、计算密集一些的 vector kernel。

它主要压力在：

- unit-stride load/store；
- vector register file 带宽；
- vector integer multiply / MAC；
- lane 内 `vmacc` 吞吐；
- 多输入数组同时流过 VLSU。

每个 vector chunk 需要读：

```text
digits
av
bv
out0
out1
```

然后写：

```text
out0
out1
```

所以即使它使用 `vmacc`，也不是纯 compute-only kernel。它同时有比较明显的 memory traffic。

但是相比 `fhe_signed_decomp_direct`，它没有 scratch buffer 的跨 digit 往返；相比 `fhe_auto_precomp`，它没有 indexed gather；相比 `fhe_moddown_step`，它没有 Barrett 的长 reduction 链。

因此它当前更像：

> unit-stride memory + vector MAC throughput bound。

如果换成真正的 modular MAC，瓶颈会进一步向 vector multiply-high / Barrett reduction / conditional subtract 移动。

## 6. 对硬件扩展的启发

这个测试给出的启发是：

> FastKSCoreExt 的硬件友好形态不是 OpenFHE 当前对象表达式，而是 raw-array fused MAC。

这对后续 RVV-based extension 很关键。因为我们要说服别人“扩展是自然的”，不能只说软件里某个 C++ 函数慢，而要说明：

1. 慢的 workload 是 EvalRotate / MatVec 里的 keyswitch；
2. keyswitch 的一个核心结构是 digit × key accumulation；
3. 这个结构天然适合 vector lanes 做连续 polynomial MAC；
4. 现有软件对象层会引入额外临时对象，raw fused dataflow 能更接近硬件；
5. 如果进一步支持 modular MAC / Barrett reduction fusion，才可能形成有说服力的 RVV-based hardware extension 点。

所以 `fhe_fastks_inner` 的意义不是证明“普通 vmacc 就够了”，而是证明 FastKSCoreExt 可以被整理成非常规则的向量内积形态。

真正的硬件扩展方向应该继续落到：

- modular MAC fusion；
- 减少 `acc + digit*key mod q` 的多次 load/store；
- 减少 Barrett reduction 指令链；
- 让 FastKSCoreExt 这种 repeated polynomial MAC 更接近专门的数据通路。

## 7. 当前结论

`fhe_fastks_inner` 是一个有用但必须标注限制的 smoke baseline。

结论如下：

- Ara 上 RVV 相对 scalar 约 6.05x；
- 当前参数很小：`N=256, digits=1, towers=2`，不能直接代表完整 keyswitch；
- 当前 kernel 使用普通 `vmacc`，没有 modular reduction，因此不能替代真正的 `poly_mac_rvv`；
- 它证明 FastKSCoreExt 的 raw-array fused inner loop 在 Ara 上是硬件友好的；
- 它支持后续继续分析 `fhe_poly_mac_direct`，也支持把 FastKSCoreExt 作为 CKKS EvalRotate 硬件扩展候选方向之一。

在当前分析序列里，`fhe_fastks_inner` 的定位是：

> FastKSCoreExt 数据流的最小正例；真正的 modular MAC 结论要等 `fhe_poly_mac_direct`。
