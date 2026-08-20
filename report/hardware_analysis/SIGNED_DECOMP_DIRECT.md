# Ara2 Benchmark 分析 8：Signed Decomposition Direct

日期：2026-07-10

本文分析第八个测试：

```text
fhe_signed_decomp_direct
```

这个测试对应 TFHE / RingGSW accumulator 里的 signed digit decomposition，也就是 gadget decomposition 路径。它和 CKKS EvalRotate 里的 ModDown / FastKS 不完全是一条主线，但它对我们很重要，因为之前软件工作里它是 TFHE bootstrap 加速的关键亮点之一。

这份报告要回答两个问题：

1. 这个 signed decomposition 在 Ara2 上到底跑成什么样；
2. 为什么它和之前 gem5 / 软件报告里的 9.11x 加速差异很大。

## 1. 这个测试测了什么

Ara 入口：

```text
external_repos/ara/apps/fhe_signed_decomp_direct/main.c
external_repos/ara/apps/fhe_signed_decomp_direct/kernel/signed_decomp_direct.c
decomp/signed_decomp_rvv.c
```

当前有效结果来自轻量配置：

```text
N = 1024
Q = 134480641
gBits = 9
digitsG2 = 4
reps = 16
VLEN = 512
config = 2_lanes_512
```

每次调用处理两个输入多项式：

```text
ct0[N]
ct1[N]
```

输出 4 个 digit 多项式：

```text
out[4][N]
```

每个 coefficient 上的逻辑大致是：

```text
1. center:
   d = t < Q/2 ? t : t - Q

2. discard first digit:
   r = sign_extend(low gBits of d)
   d = (d - r) >> gBits

3. main digit loop:
   repeat digitsG2/2 pairs:
     r0 = sign_extend(low gBits of d0)
     d0 = (d0 - r0) >> gBits
     if r0 < 0: r0 += Q
     out[digit0][k] += r0

     r1 = sign_extend(low gBits of d1)
     d1 = (d1 - r1) >> gBits
     if r1 < 0: r1 += Q
     out[digit1][k] += r1
```

它没有 modular multiplication，也没有 NTT。主要操作是：

- signed/unsigned compare；
- shift left / arithmetic shift right；
- sub；
- conditional add；
- output accumulation。

从算法形态看，它应该是 RVV 很容易表达的逐 coefficient kernel。

## 2. Ara RTL 结果

日志：

```text
hardware_baseline/logs/ara_small_light2_20260709_231337/run_fhe_signed_decomp_direct.log
```

结果：

| 项目 | cycles |
|---|---:|
| scalar-sw-cycles | 1830980 |
| sw-cycles | 1243262 |
| hw-cycles | 1243144 |

Ara 上 RVV 相对 scalar 的加速约为：

```text
1830980 / 1243262 = 1.47x
```

按每次 decomposition call 折算：

| 项目 | cycles / call |
|---|---:|
| scalar | 114436 |
| RVV | 77704 |

如果按输出 digit 元素计数：

```text
N * digitsG2 * reps = 1024 * 4 * 16 = 65536
```

则：

| 项目 | cycles / output digit element |
|---|---:|
| scalar | 27.94 |
| RVV | 18.97 |

这个结果很明确：Ara 上确实有 RVV 加速，但加速幅度很小，远低于之前 gem5 / 软件报告里的 signed decomposition 结论。

## 3. 和 gem5 / 软件结果怎么对照

之前 TFHE 软件报告里的 signed decomposition 结果是：

```text
bench_signed_decomp: STD128, N=1024, digitsG2=4, REPS=1006

Scalar per-call = 30737 cycles
RVV per-call    =  3374 cycles
Speedup         =  9.11x
```

而 Ara 当前结果是：

```text
Scalar per-call = 114436 cycles
RVV per-call    =  77704 cycles
Speedup         =  1.47x
```

这不是一个小误差，而是结构性差异。

这里不能把两边强行说成“对得上”。更合理的解释是：

- gem5 / 软件结果说明 signed decomposition 在当前 gem5 参数和软件测试环境下非常适合 RVV；
- Ara RTL 结果说明，同一个方向移到 Ara2 上时，当前 RVV direct-port 实现没有发挥出类似收益；
- 这个差异本身就是硬件 baseline 需要记录的重要事实。

尤其要注意，Ara 版 RVV 不是简单地“把 scalar 内层循环向量化”。

scalar 版本在每个 coefficient 内部这样做：

```text
d0, d1 留在标量寄存器里
连续做 discard 和 digit loop
最后写 output
```

而 RVV 版本为了沿 N 维度向量化，需要把跨 digit 轮使用的 remainder 存到 scratch：

```text
Step 1/2:
  load ct0/ct1
  compute d0/d1
  store scratch0/scratch1

每个 digit pair:
  load scratch0/scratch1
  shift/sub/update d0/d1
  store scratch0/scratch1
  load output
  add digit
  store output
```

也就是说，Ara RVV 版本引入了比较明显的 scratch memory traffic。这个 traffic 在 scalar 版本里并不存在，因为 scalar 可以把 `d0/d1` 保持在寄存器变量里直到该 coefficient 的所有 digit 处理完。

这很可能是 Ara 上加速比只有 1.47x 的主要原因之一。

## 4. 它在 TFHE / FHE 结构里的位置

在 TFHE gate bootstrap / blind rotation 里，SignedDigitDecompose 位于 accumulator 更新路径中。之前软件报告里，它和 NTT/INTT、ModMul 一起构成 TFHE 热路径：

```text
NTT / INTT
ModMul
SignedDigitDecompose
```

旧软件分析中，SignedDigitDecompose 是非常重要的 RVV 收益来源：

```text
SignedDigitDecompose: 30.9M -> 3.4M, 9.11x
```

并且它把 TFHE gate bootstrap 的整体外推加速从较低水平继续推高。

但是 Ara 的当前结果提醒我们：如果后续要把 TFHE 也纳入 RVV-based hardware extension 叙事，不能直接照搬 gem5 的 signed decomposition 加速比。至少需要先回答：

- 当前 Ara 版 signed decomposition 为什么这么慢；
- 是 Ara2 对 shift/mask/scratch traffic 的真实限制；
- 还是我们的 RVV kernel 数据流写法不适合 Ara；
- 或者 gem5 对这些指令/访存的代价过于乐观。

在这些问题解决前，SignedDecomp 可以作为 TFHE 方向的重要观察对象，但不能直接作为“已经证明硬件收益很大”的证据。

## 5. 放到 RVV 硬件架构里看

从 Ara2 微架构角度看，`fhe_signed_decomp_direct` 的压力和 Barrett / ModDown 不一样。

它几乎不压：

- vector multiplier；
- modular reduction datapath；
- indexed load；
- permutation network。

它主要压：

- vector integer shift；
- arithmetic right shift；
- compare/mask；
- masked add；
- unit-stride load/store；
- scratch buffer 往返；
- output accumulation 的 load-add-store。

这个 kernel 的理论优势是：所有 coefficient 独立，可以沿 N 维度向量化。

但它的现实问题是：digit 分解存在串行依赖：

```text
下一轮 digit 使用上一轮更新后的 d
```

scalar 可以在单个 coefficient 内用寄存器连续处理这个依赖；RVV 沿 N 维度处理时，为了跨 vector loop 保存每个 coefficient 的 `d`，当前实现选择了 scratch 数组。于是每一轮 digit 都多了 scratch load/store。

因此它在 Ara 上更像是：

> shift/mask-heavy + scratch-memory-bound 的混合 kernel。

这个分类和 gem5 软件报告里“移位+条件加法延迟低、流水线利用率高”的判断并不完全矛盾。两者的差异在于：Ara RTL 中 scratch memory、vector loop、mask/shift 指令实际代价被体现得更具体，而 gem5 当前参数可能没有把这些因素压得这么重。

## 6. 对硬件扩展的启发

这个测试的启发不是“马上给 signed decomposition 做新指令”，而是更谨慎的一条：

> 对于带 digit 依赖的 decomposition，RVV 软件写法会影响硬件表现；如果扩展方向要支持 TFHE decomposition，应该先优化数据流，而不是只看指令种类。

可能的方向包括：

- 减少 scratch load/store；
- 把两个输入 poly 或多个 digit 的处理更紧密地融合；
- 让 decomposition 的 sign-extend / shift / correction 形成更短的 vector 指令链；
- 或者考虑是否存在面向 gadget decomposition 的 fused operation。

但现在还不能直接下结论说它一定是 ISA 扩展优先级最高的对象。原因是：

- Ara 上当前实现收益不高；
- 它主要服务 TFHE 路径，而当前项目主线仍然更偏 CKKS MatVec / EvalRotate；
- 需要先判断这个 1.47x 是硬件本身限制，还是当前 direct-port 实现的数据流问题。

## 7. 当前结论

`fhe_signed_decomp_direct` 是一个必须保留、但需要谨慎解释的 benchmark。

结论如下：

- 它对应 TFHE signed gadget decomposition，是之前软件工作里的重要优化点；
- Ara 上当前 RVV 只得到约 1.47x，加速远低于 gem5 / 软件报告里的 9.11x；
- 主要可疑原因是当前 RVV 实现为了沿 N 维向量化，引入了 scratch buffer 往返，而 scalar 内层可以把 digit 状态留在寄存器里；
- 从硬件分类看，它不是 multiply-bound，而是 shift/mask + scratch-memory 混合受限；
- 后续如果要把 TFHE decomposition 纳入硬件扩展论证，需要先单独研究这个 Ara/gem5 差异，不能直接引用旧的 9.11x 当作硬件结论。

所以，在当前 Ara2 baseline 中，SignedDecomp 的定位是：

> TFHE 方向的重要风险点和差异点，而不是已经收敛的强结论。
