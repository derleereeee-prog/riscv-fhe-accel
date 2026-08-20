# Ara2 Benchmark 分析 5：ApproxModDown Final Step

日期：2026-07-10

本文分析第五个测试：

```text
fhe_moddown_step
```

这个测试比 Barrett、NTT butterfly、auto precomp 更接近 CKKS keyswitch 的真实结构。它不是单独测一个叶子指令序列，而是把 ApproxModDown 最后一类常见操作抽出来：

```text
modular subtraction + vector-by-scalar Barrett multiplication/reduction
```

所以它的价值是：观察一个“小型复合算子”在 Ara2 上的成本，而不是只看纯 arithmetic 或纯 copy。

## 1. 这个测试测了什么

Ara 入口：

```text
external_repos/ara/apps/fhe_moddown_step/main.c
external_repos/ara/apps/fhe_moddown_step/kernel/moddown_step.c
```

输入参数：

```text
N = 4096
sizeQ = 7
VLEN = 512
config = 2_lanes_512
```

数据结构是：

```text
src[7][4096]
switched[7][4096]
out[7][4096]
q[7], pinv[7], mu[7]
```

每个 tower 上，对每个 coefficient 做：

```text
diff = src - switched mod q
out  = Barrett(diff * pinv mod q)
```

RVV kernel 的主循环包含：

```text
vle64(src)
vle64(switched)
vsub
vadd(q)
vmsltu
vmerge
vmulhu(diff, pinv)
vmul(diff, pinv)
shift/or 估计商
vmulhu(x1, mu)
vmul(x1, mu)
shift/or
vmul(q_est, q)
vsub
两次 conditional subtract
vse64(out)
```

也就是说，它同时包含三类压力：

- unit-stride vector load/store；
- modular add/sub correction；
- 64-bit vector multiply / multiply-high / Barrett reduction。

这和单独 `fhe_barrett` 的区别在于：`fhe_barrett` 只看模乘归约本身，而这里还把 keyswitch / moddown 中常见的 “先减再乘常数再归约” 串起来了。

## 2. Ara RTL 结果

日志：

```text
hardware_baseline/logs/ara_small_20260709_213648/run_fhe_moddown_step.log
```

结果：

| 项目 | cycles |
|---|---:|
| scalar-sw-cycles | 1497733 |
| sw-cycles | 753665 |
| hw-cycles | 753307 |

总输出元素数：

```text
7 * 4096 = 28672
```

按输出元素折算：

| 项目 | cycles / element |
|---|---:|
| scalar | 52.24 |
| RVV | 26.27 |

Ara 上 RVV 相对 scalar 的加速约为：

```text
1497733 / 753665 = 1.99x
```

这个加速比明显低于单独 Barrett：

```text
fhe_barrett:      7.05x
fhe_moddown_step: 1.99x
```

这说明一件事：当我们从纯模乘 kernel 进入更接近 keyswitch 的复合算子以后，RVV 的收益会被更多非乘法部分摊薄，包括额外 load/store、borrow mask、merge、跨 tower 循环开销、以及更长的指令依赖链。

## 3. 和 gem5 / 软件结果怎么对照

gem5 软件 profile 里，ApproxModDown 是 EvalRotate / keyswitch 的主要组成部分之一。

已有 profile 中：

```text
2x ApproxModDown total: 1,926,553 cycles
占 EvalRotate: 27.4%
```

这意味着 ApproxModDown 不是边角开销，而是 EvalRotate 的主干路径之一。

不过这里要小心对应关系：

- gem5 里的 ApproxModDown 是 OpenFHE 真实函数路径的一部分；
- Ara 的 `fhe_moddown_step` 是 synthetic final-step；
- Ara 测试没有完整覆盖 OpenFHE 中的对象构造、basis switching 全流程、临时 DCRTPoly 生命周期；
- 但它覆盖了其中一个非常核心的低层模式：`modsub + constant multiply + Barrett reduce`。

所以这个测试不能直接等同于完整 `ApproxModDown`，但可以作为 ApproxModDown 内部 arithmetic/dataflow 混合段的硬件基线。

从对照意义上说，它比单独 Barrett 更重要。因为完整 keyswitch 并不会只调用“孤立的模乘”，而是不断执行这种带输入差分、常数乘法、模归约、写回的组合操作。

## 4. 它在 CKKS / FHE 结构里的位置

CKKS EvalRotate 的主要结构可以粗略写成：

```text
Automorphism
PrecomputeCore
FastKeySwitchCoreExt
ApproxModDown
```

ApproxModDown 的任务是把扩展 basis 上的结果压回目标 basis。这个过程中会出现大量逐 coefficient / 逐 tower 的模运算，其中很常见的就是：

```text
从两个中间结果做模减
乘以预计算常数
做 Barrett 或类似 reduction
写回目标 tower
```

`fhe_moddown_step` 正是在测这一类模式。

它和 FHE 主线的关系比 `fhe_modadd_direct` 更强：

- ModAdd 主要代表 EvalAdd / elementwise 对照；
- ModDown 直接落在 keyswitch 的主路径；
- keyswitch 又是 EvalRotate 和 MatVec 中 rotation 成本的核心来源。

所以如果后续要讲 RVV-based extension 支持 CKKS MatVec / EvalRotate，ApproxModDown 这一类复合算子必须被纳入重点，而不是只看 NTT 或 Barrett。

## 5. 放到 RVV 硬件架构里看

从 Ara2 微架构角度看，`fhe_moddown_step` 同时压到多个模块。

首先，它压 vector memory：

```text
src load
switched load
out store
```

每个元素至少有两个 64-bit 输入和一个 64-bit 输出。

其次，它压 vector integer arithmetic：

```text
vsub / vadd / vmerge / compare
```

这些指令本身不重，但它们在每个 Barrett 之前都要执行，并且会增加 dependency chain。

第三，它压 vector multiplier：

```text
vmul
vmulhu
```

Barrett 里需要多次 low/high multiply。对 Ara 这种 lane-based vector unit 来说，vector multiplier 的吞吐和 latency 会直接影响这类 kernel。

第四，它有较多 scalar-to-vector 常数操作：

```text
pinv[t], q[t], mu[t]
```

这些常数按 tower 改变，而不是每个元素改变。这对 RVV 来说是比较适合的，因为可以用 vector-scalar 指令。但每个 tower 仍然要重新设置 shift 参数和常数。

因此这个 kernel 不是单纯 memory-bound，也不是单纯 compute-bound。更准确地说，它是：

> vector modular arithmetic 和 unit-stride memory 混合受限，核心压力在 64-bit mul/mulhu reduction 链，同时被 load/store 和 mask correction 摊薄。

## 6. 对硬件扩展的启发

这个测试给出的最重要信号是：

> 单独优化 Barrett 可能不够，后续更值得考虑的是把 FHE 常见的 “sub + const-mul + reduce” 这种短链条整体看待。

如果只给出一个更快的 vector multiply，收益会被周围的 compare、merge、load/store、conditional subtract 吃掉一部分。`fhe_barrett` 中 RVV 能有 7x 加速，但到了 `fhe_moddown_step` 只有约 2x，就是这个现象。

从 RVV-based extension 的角度，潜在方向不是马上定义成具体指令，而是先形成判断：

- 如果扩展只服务单个 `a*b mod q`，它解释不了 ApproxModDown 的全部成本；
- 如果扩展能覆盖 `diff = a-b mod q` 和 `diff * const mod q` 的组合，和 keyswitch 的关系会更自然；
- 如果还能减少中间 vector register 往返、mask correction 指令数、或者 Barrett 多步估商序列，才可能对 EvalRotate 主路径产生更明显影响。

这也解释了为什么这个测试比 `fhe_barrett` 更接近架构论证：

`fhe_barrett` 告诉我们“模乘归约值得向量化”，而 `fhe_moddown_step` 告诉我们“真实 keyswitch 里的模乘归约不是孤立出现的，硬件扩展要放在数据流里看”。

## 7. 当前结论

`fhe_moddown_step` 是当前已分析的小型 benchmark 里最值得重点关注的一个。

结论如下：

- 它对应 CKKS keyswitch / EvalRotate 里的 ApproxModDown 主路径；
- Ara 上 RVV 相对 scalar 约 2x，低于纯 Barrett，说明复合 dataflow 会显著摊薄单点 arithmetic 优化收益；
- 它同时包含 vector memory、modsub correction、vector-scalar Barrett reduction，不是单一瓶颈；
- 后续如果做 RVV-based extension，应该优先考虑这类 keyswitch 复合模式，而不是只围绕单独 Barrett microkernel 讲故事。

因此，在当前硬件分析序列里，`fhe_moddown_step` 可以作为第一批“真正接近后续 ISA 扩展候选对象”的测试。
