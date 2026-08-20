# 组会汇报讲稿：Ara2 开源 RVV 架构与 FHE 加速应用

日期：2026-07-10

## 0. 这次汇报想讲清楚什么

这次汇报的主线不是单独介绍一个开源项目，也不是单独汇报一个 benchmark 数字，而是说明：

> 我们把前期基于 RVV 的 FHE 软件加速工作，进一步放到了 Ara2 这个开源 RVV RTL 架构上，用它建立未扩展 RVV 硬件 baseline，并判断后续 FHE-oriented RVV/ISA 扩展应该落在哪些硬件瓶颈上。

可以用一句话开场：

> 前期我们主要证明了手写 RVV kernel 在 gem5 和 OpenFHE 调用路径里有加速效果；现在这一步是把这些 kernel 和 workload 映射到一个真实 RTL 级 RVV 架构 Ara2 上，看它们在硬件里到底消耗 arithmetic、memory、permutation 还是 dataflow 资源。

这次建议讲四件事：

1. Ara2 是什么，为什么它适合做我们当前阶段的硬件 baseline；
2. Ara2 和 gem5 / OpenFHE 的关系是什么；
3. 我们现在怎么把 FHE kernel 和 workload 放到 Ara2 上跑；
4. 以 Barrett 和 MatVec-like 为例，说明 Ara2 能给后续硬件扩展提供什么判断依据。

## 1. 背景：我们为什么要找 Ara2

我们之前的工作主要在软件和模拟器层面：

- 在 OpenFHE 相关路径中识别热点，例如 Barrett 模乘、NTT、modadd、poly MAC、automorphism、ApproxModDown、keyswitch 等；
- 为其中一部分底层 kernel 写 RVV 实现；
- 在 gem5 中用 RISC-V/RVV 模型评估 scalar 和 RVV 的 cycle 差异；
- 初步证明 RVV 对 FHE 中大量数组级模运算是有效的。

但是，只停留在 gem5 或软件接口层面有一个问题：

> gem5 能帮助我们快速探索趋势，但它不是一个完整 RTL 级向量硬件实现。它不一定准确反映真实 RVV 架构里的 dispatcher、sequencer、vector lane、VRF、VLSU、mask、writeback 等硬件成本。

如果后续目标是做硬件/ISA 扩展，就不能只问“这个 kernel 在软件上能不能加速”，还要问：

- 它在真实 RVV 硬件里主要卡在哪里；
- 是 lane-local arithmetic 太长，还是访存太重；
- 是 unit-stride load/store，还是 gather/scatter 或 permutation；
- 是单个 kernel 的问题，还是复合算子 dataflow 的问题；
- 如果增加硬件面积，应该优先加速哪一类操作。

所以我们需要一个开源、可运行、可修改、足够接近真实硬件的 RVV 架构作为 baseline。Ara2 就是这个位置。

## 2. Ara2 是什么

Ara2 可以理解为：

> 一个开源的 RISC-V Vector 架构 RTL 实现，它把标量 RISC-V core 和 RVV 向量协处理器组合起来，可以运行向量程序，并在 RTL 层面统计 cycle 和硬件行为。

在我们这里，Ara2 的价值主要有三点。

第一，它不是纯软件模拟器，而是 RTL 级硬件平台。

这意味着它会体现更多真实硬件成本，例如：

- vector 指令从 scalar core 发给 vector coprocessor 的调度成本；
- vector sequencer 对指令流的管理；
- vector register file 的读写压力；
- lane 内整数乘法、移位、逻辑、比较、mask 操作；
- VLSU 对连续访存、非连续访存的处理；
- 不同 lane 数、VLEN 配置对性能的影响。

第二，它是 RVV 架构，而不是专用 FHE 加速器。

这和我们当前方向是一致的。我们的目标不是马上设计一个完全独立的大 FHE accelerator，而是先研究：

> 在通用 RVV 架构上，FHE 的哪些核心模式已经能被较好支持，哪些模式仍然暴露出值得扩展的硬件瓶颈。

第三，它是开源架构，后续有机会改。

如果 baseline 分析发现某些 kernel 长期被同一种 RVV 指令序列限制，例如 modular multiply / modular reduction 的指令链过长，或者 automorphism 里的 data movement 代价很高，那么 Ara2 可以作为后续尝试 RVV-based extension 的实验平台。

## 3. Ara2 和 gem5、OpenFHE 的关系

这里需要讲清楚一个很重要的区别：Ara2 上我们一般不直接调用 OpenFHE 的高级接口。

### 3.1 gem5 阶段更接近软件接口实验

在 gem5 阶段，我们做过一些更接近软件栈的事情：

- 从 OpenFHE 的调用路径中找到热点；
- 在类似 `ModMulEq`、`ModMulNoCheckEq`、poly MAC、MatVec 等路径中接入 RVV kernel；
- 用 benchmark 或 OpenFHE-like 调用方式比较 scalar 与 RVV。

所以 gem5 阶段更适合回答：

> 如果在软件库路径里替换某些底层 kernel，整体有没有加速趋势？

它的优点是接近软件接口，能说明优化是否有算法和软件栈意义。

### 3.2 Ara2 阶段更接近硬件结构实验

Ara2 的 app 环境更接近 bare-metal benchmark。一个典型 Ara app 是：

```text
main.c
kernel/*.c
静态数组或简单初始化数据
scalar reference
RVV kernel
timer / hw counter
correctness check
```

它不适合直接承载完整 OpenFHE C++ 软件栈。OpenFHE 依赖复杂的 C++ 模板、对象、内存管理、运行时和宿主系统环境，而 Ara2 当前的 benchmark 更适合运行小而明确的 C/RVV kernel。

所以 Ara2 阶段的策略是：

> 不直接调用 OpenFHE 的高级接口，而是把 OpenFHE 接口背后的核心计算流拆出来，构造成 Ara bare-metal 版本的 `*-like` workload。

也就是说，gem5 和 Ara2 的分工是：

| 层次 | 主要回答的问题 |
|---|---|
| OpenFHE / gem5 | RVV kernel 放进软件接口路径后有没有收益 |
| Ara2 RTL | 这些 kernel / workload 映射到真实 RVV 硬件后，瓶颈在哪 |

可以在组会上这样说：

> gem5 帮我们看软件接口中的收益，Ara2 帮我们看硬件结构中的瓶颈。两者不是互相替代，而是上下两层证据。

## 4. 我们在 Ara2 里怎么实现 FHE workload

整体方法是把 FHE workload 拆成三层。

第一层是基础 kernel：

- Barrett modular multiplication；
- NTT butterfly；
- modular add/sub；
- poly MAC；
- automorphism / permutation；
- copy/layout。

第二层是 keyswitch / dataflow 组件：

- FastKS inner；
- ApproxModDown step；
- signed decomposition；
- SwitchCRTBasis-like；
- layout movement。

第三层是复合算子或 workload-like：

- EvalMult(ct, pt)-like；
- EvalRotate-like；
- MatVec-like；
- TFHE bootstrap-like。

这些 app 不是完整 OpenFHE 接口本身，而是保留核心计算结构的 bare-metal 版本。例如：

```text
OpenFHE EvalMult(ct, pt)
        ↓
NTT butterfly + pointwise modular multiply + accumulation
        ↓
Ara2 fhe_evalmult_pt_like
```

```text
OpenFHE EvalRotate
        ↓
automorphism + copy/layout + keyswitch + moddown
        ↓
Ara2 fhe_evalrotate_like
```

```text
OpenFHE MatVec
        ↓
baby-step/giant-step rotations + diagonal multiply + accumulation
        ↓
Ara2 fhe_matvec_like
```

这种拆法的好处是：

- 每个 workload 的计算结构和 OpenFHE 热路径对应；
- 每个基础 kernel 的 scalar 与 RVV 都可以对比；
- correctness 可以通过 scalar reference 校验；
- cycle 可以直接在 Ara RTL 上测；
- 最后可以判断瓶颈属于 arithmetic、memory、permutation 还是复合 dataflow。

## 5. 示例一：Barrett 模乘

Barrett 是第一个分析的基础 benchmark。

Ara2 入口是：

```text
external_repos/ara/apps/fhe_barrett/main.c
external_repos/ara/apps/fhe_barrett/kernel/barrett.c
```

我们自己的 gem5/Ara 对齐版本是：

```text
pmul/bench_barrett_ara_compat.c
pmul/barrett_rvv.c
pmul/barrett_scalar_rvv.c
```

### 5.1 Barrett 测了什么

这个 benchmark 做的是逐元素模乘：

```text
out[i] = a[i] * b[i] mod q
```

参数是：

```text
N = 4096
q = 1125899906842597, q 约 50 bit
VLEN = 512
config = 2_lanes_512
```

程序结构是：

1. 用标量 Barrett 算 `res_s`；
2. 用 RVV Barrett 算 `res_v`；
3. 比较 `res_s` 和 `res_v`；
4. 输出 scalar 和 RVV cycle。

RVV kernel 的核心指令序列是：

```text
vle64(a)
vle64(b)
vmulhu / vmul
shift / or
vmulhu / vmul
shift / or
vmul q_est * q
sub
compare + masked sub
compare + masked sub
vse64(out)
```

也就是说，它主要压的是：

- vector integer multiply；
- high-half multiply；
- shift / logic；
- mask compare；
- masked subtract；
- unit-stride load/store。

它基本不压：

- slide；
- gather/scatter；
- complicated permutation；
- layout transform。

### 5.2 Ara2 结果

Ara2 上当前结果是：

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

加速比约为：

```text
588915 / 83548 = 7.05x
```

gem5 旧结果是：

| 平台 | scalar cycles / element | RVV cycles / element | speedup |
|---|---:|---:|---:|
| gem5 | 29.7 | 4.5 | 6.5x |
| Ara2 RTL | 143.8 | 20.4 | 7.05x |

这里不能直接说 Ara2 比 gem5 慢几倍，因为两边模型不同：

- gem5 是抽象 O3 + 抽象 RVV FU timing；
- Ara2 是 CVA6 + Ara vector coprocessor 的 RTL；
- gem5 benchmark 做了 best-of 多次取优；
- Ara2 bare-metal app 是单次测试；
- Ara2 会体现更多真实向量系统成本。

但是，两边结论一致：

> Barrett 是一个 RVV 能稳定加速的 arithmetic-heavy FHE kernel。

### 5.3 Barrett 对硬件扩展的启发

Barrett 在硬件上主要是 lane-local arithmetic。

因为 `out[i]` 只依赖同一个下标的 `a[i]` 和 `b[i]`，元素之间没有跨 lane 依赖；load/store 也是连续地址。因此它不是 data movement 复杂造成的瓶颈，而是每个元素内部的 modular multiply / reduction 指令链比较长。

所以 Barrett 给出的可能扩展方向是：

```text
RVV lane-local modular multiply / modular reduction assist
```

可能收益来源包括：

- 减少 `vmulhu + vmul + shift/or + vmul + sub + mask-sub` 的长指令链；
- 降低 vector register file operand traffic；
- 降低 mask compare 和 masked subtract 的数量；
- 让模乘结果更接近一条或少数几条 vector micro-op。

但这里也要谨慎。Barrett 本身已经能被 RVV 稳定加速，Ara2 上约 7 倍，gem5 上约 6.5 倍。进一步做专用扩展是否值得，取决于：

- Barrett 在完整 workload 里的占比；
- `ApproxModDown`、keyswitch、layout movement 是否更重；
- 额外硬件面积能否被端到端收益摊销。

因此当前结论不是“马上做 Barrett 指令”，而是：

> Barrett 证明了 FHE 的基础模乘天然适合 RVV lane-local arithmetic；下一步要看完整 workload 中 arithmetic 与 data movement 的相对占比，再决定扩展优先级。

## 6. 示例二：MatVec-like 在 Ara2 里怎么做

用户可能会问：

> 如果 Ara2 里不能直接调用 OpenFHE 的 MatVec 接口，那 MatVec 怎么实现？

答案是：

> 在 Ara2 里不调用完整 OpenFHE MatVec 接口，而是构造 `fhe_matvec_like`，复现 MatVec 中最关键的 baby-step/giant-step rotation、diagonal multiply、accumulation 数据流。

Ara2 入口是：

```text
external_repos/ara/apps/fhe_matvec_like/main.c
external_repos/ara/apps/fhe_matvec_like/kernel/matvec_like.c
```

它的核心结构可以写成：

```text
result = 0

for g in GIANT:
    inner = 0
    for j in BABY:
        rot = automorph(ct, baby_map[j])
        inner += diag[j] * rot mod q

    tmp = automorph(inner, giant_map[g])
    result += tmp mod q
```

对应到 Ara2 RVV 代码里是：

```text
automorph_precomp_rvv(rot_v, ct, baby_map[j], N)
poly_mac_rvv(inner_v, diag[j], rot_v, N, Q, ...)
automorph_precomp_rvv(tmp_v, inner_v, giant_map[g], N)
modadd_rvv_u64(result_v, tmp_v, result_v, N, Q)
```

也就是说，MatVec-like 由几个已经拆出来的 kernel 拼成：

| 组件 | 对应意义 | 主要硬件压力 |
|---|---|---|
| `automorph_precomp_rvv` | rotation / automorphism | indexed load 或 permutation/data movement |
| `poly_mac_rvv` | diagonal multiply + accumulate | modular arithmetic |
| `modadd_rvv_u64` | result accumulation | unit-stride add/sub |

这个 workload 比 Barrett 更接近真实 FHE 复合路径，因为它同时包含：

- rotation / automorphism；
- diagonal polynomial multiply；
- modular multiply；
- modular add；
- baby-step/giant-step accumulation。

因此，MatVec-like 的作用不是替代完整 OpenFHE MatVec，而是帮助我们回答：

> 当 MatVec 的核心数据流进入 Ara2 RVV 硬件时，主要时间花在 rotation/permutation，还是 modular arithmetic，还是 accumulation/data movement？

这正是后续硬件扩展需要的信息。

## 7. 示例三：EvalRotate-like 与 EvalMult-like 的作用

除了 Barrett 和 MatVec-like，现在 Ara2 里也有更接近 OpenFHE 复合算子的入口。

### 7.1 EvalMult(ct, pt)-like

入口：

```text
external_repos/ara/apps/fhe_evalmult_pt_like/main.c
```

它把 EvalMult(ct, pt) 相关路径抽象成：

```text
NTT butterfly
pointwise modular multiply
poly MAC / accumulation
```

代码结构上，它反复执行：

```text
ntt_bfly_rvv(...)
poly_mac_rvv(...)
```

它比单独 Barrett 更接近 EvalMult，因为它把 NTT butterfly 和 modular multiply/accumulate 放在一起看。

### 7.2 EvalRotate-like

入口：

```text
external_repos/ara/apps/fhe_evalrotate_like/main.c
```

它把 EvalRotate 相关路径抽象成多个阶段：

```text
automorphism / precomputed permutation
copy/layout
FastKS inner
ApproxModDown step
```

这个 workload 很重要，因为 EvalRotate/keyswitch 往往不只是 arithmetic-heavy，还包含大量 data movement 和 layout 变化。

它可以帮助我们避免一个错误判断：

> 不能因为 Barrett 在 RVV 上加速很好，就认为所有 FHE workload 都主要是模乘问题。EvalRotate 和 keyswitch 里可能有同等甚至更重的 data movement / layout / basis conversion 成本。

## 8. 当前已经形成的分析框架

现在我们的分析框架可以总结成：

```text
FHE 高层算子
    ↓
拆成 kernel / dataflow
    ↓
写 scalar reference + RVV kernel
    ↓
gem5 看软件路径收益
    ↓
Ara2 RTL 看硬件结构瓶颈
    ↓
判断 RVV-based extension 方向
```

每个 Ara2 benchmark 都应该回答六个问题：

1. 这个测试在 FHE 结构里对应什么；
2. 它的输入规模和参数是什么；
3. scalar 与 RVV cycle 是多少；
4. 和 gem5 有没有对应结果，趋势是否一致；
5. 它主要压 arithmetic、memory、permutation 还是 dataflow；
6. 它对后续 ISA / 硬件扩展有没有启发。

这个框架的好处是，后续不会只盯着某个孤立 speedup，而是把每个 speedup 放回 FHE 结构和 RVV 硬件结构里解释。

## 9. 当前阶段结论

目前可以对老师总结为：

> 我们已经从软件 RVV 加速阶段，过渡到基于 Ara2 的硬件 baseline 阶段。Ara2 作为开源 RVV RTL 架构，可以帮助我们观察 FHE kernel 在真实向量硬件里的 arithmetic、memory、permutation 和 dataflow 成本。

Barrett 的初步结果说明：

> 基础 modular multiplication 能被 RVV 稳定加速。Ara2 上 scalar 到 RVV 约 7.05 倍，gem5 上约 6.5 倍，两边趋势一致。这证明 FHE arithmetic kernel 放到 RVV lane 上是合理的。

但更重要的是：

> Barrett 只是 arithmetic-side baseline。完整 FHE workload 还包含 automorphism、layout movement、keyswitch、ApproxModDown、basis conversion 等复合路径。后续需要继续分析 MatVec-like、EvalRotate-like、EvalMult-like 和 TFHE bootstrap-like，判断真正值得做硬件扩展的是 modular arithmetic，还是 data movement / permutation / moddown dataflow。

当前后续方向可以分成三类：

1. arithmetic extension：例如 vector modular multiply / modular reduction assist；
2. data movement extension：例如更适合 automorphism / permutation / layout 的访存或重排支持；
3. composite dataflow optimization：例如针对 ApproxModDown、keyswitch、MatVec 的跨 kernel 数据复用和布局优化。

最终目标不是为某一个 microbenchmark 做特殊优化，而是：

> 找到 FHE 端到端热路径中反复出现、占比足够高、并且现有 RVV 支持仍然不够理想的硬件模式。

## 10. 组会口头版讲稿

下面是一版可以直接照着说的讲稿。

大家好，我这次主要汇报一下我最近找到并使用的 Ara2 这个开源 RVV 架构，以及我们怎么把之前的 FHE/RVV 工作放到 Ara2 上做硬件 baseline。

前期我们的工作主要在软件和 gem5 层面。我们从 OpenFHE 的调用路径里找了一些热点，比如 Barrett 模乘、NTT、poly MAC、automorphism、ApproxModDown、keyswitch 等，然后给其中一些底层 kernel 写了 RVV 版本，再用 gem5 去看 scalar 和 RVV 的 cycle 差异。这个阶段主要回答的是：如果在软件库路径里替换成 RVV kernel，是否有加速趋势。

但如果后面要讨论硬件或者 ISA 扩展，只看 gem5 还不够。因为 gem5 是一个比较抽象的模型，它不一定准确反映真实 RVV 硬件里的 vector lane、VRF、VLSU、dispatcher、mask 和 writeback 等代价。所以我找了 Ara2。Ara2 是一个开源的 RISC-V Vector RTL 架构，可以运行 RVV 程序，也可以在 RTL 层面测 cycle。它比较适合作为我们后续做 RVV-based FHE extension 之前的硬件 baseline。

这里有一个关键区别：在 Ara2 里面，我们一般不直接调用 OpenFHE 的高级接口。比如 `EvalMult`、`EvalRotate`、MatVec 这些完整接口依赖 OpenFHE 的 C++ 软件栈、模板、对象和运行时，而 Ara2 当前更像 bare-metal benchmark 环境。所以我们的做法不是把完整 OpenFHE 搬进 Ara，而是把 OpenFHE 接口背后的核心计算流拆出来，写成 Ara 上的 `*-like` workload。

也就是说，gem5 更偏软件接口收益，Ara2 更偏硬件结构瓶颈。两者是上下两层证据。

以 Barrett 为例。Barrett 是 FHE 里非常基础的模乘原语，在 EvalMult、NTT pointwise multiply、keyswitch、ApproxModDown、TFHE bootstrap 里都会反复出现。Ara2 里的 `fhe_barrett` 做的就是 `out[i] = a[i] * b[i] mod q`，规模是 `N=4096`，模数大约 50 bit，VLEN 是 512。

这个 RVV kernel 的指令序列主要是 `vmulhu`、`vmul`、shift、or、sub、compare、masked subtract，再加上连续 load/store。它不涉及复杂 gather/scatter，也不涉及 permutation。所以它主要代表 lane-local arithmetic 压力。

Ara2 上结果是 scalar 大约 588915 cycles，RVV 大约 83548 cycles，加速比约 7.05 倍。gem5 上对应结果大概是 6.5 倍。虽然两边绝对 cycle 不能直接比较，因为模型不同，但趋势是一致的：Barrett 这种 arithmetic-heavy kernel 能被 RVV 稳定加速。

这个结果的意义不是说我们马上就应该做一条 Barrett 指令，而是说明 FHE 的基础模乘确实适合放在 RVV lane 里做。后续如果要进一步加速，可能方向是 lane-local modular multiply 或 modular reduction assist，用更少的 micro-op 完成现在这一长串 `vmulhu + vmul + shift + sub + mask-sub`。但是它是否值得做，还要看完整 workload 里 Barrett 占多少，以及和 moddown、keyswitch、layout movement 相比哪个更重。

再以 MatVec 为例。之前在 gem5 或 OpenFHE 路径里，MatVec 更接近通过接口调用实现。但在 Ara2 里不能这么做。所以我们现在有一个 `fhe_matvec_like`。它复现的是 MatVec 里面最核心的 baby-step/giant-step 数据流：先做 baby-step rotation，再做 diagonal multiply 和 poly MAC，然后做 giant-step rotation，最后累加到 result。

代码结构大概是：对每个 giant step，先清空 inner；对每个 baby step，调用 `automorph_precomp_rvv` 得到旋转后的密文，再用 `poly_mac_rvv` 做 diagonal multiply and accumulate；然后再对 inner 做一次 automorphism，最后用 `modadd_rvv_u64` 累加到 result。

所以 MatVec-like 不是完整 OpenFHE MatVec 接口，但它保留了最重要的硬件压力：automorphism 带来的 permutation/data movement，poly MAC 带来的 modular arithmetic，以及 result accumulation 带来的连续模加。这样我们就能在 Ara2 上判断 MatVec 的主要瓶颈到底是 arithmetic 还是 data movement。

类似地，Ara2 里还有 EvalMult(ct,pt)-like 和 EvalRotate-like。EvalMult-like 把 NTT butterfly 和 pointwise modular multiply/accumulate 放在一起看；EvalRotate-like 把 automorphism、copy/layout、FastKS inner、ApproxModDown 放在一起看。它们的作用都是把 OpenFHE 的高层接口拆成硬件可测的结构。

所以现在我们的整体路线是：从 FHE 高层算子出发，拆成基础 kernel 和 dataflow；每个 kernel 都写 scalar reference 和 RVV 版本；gem5 用来看软件路径中的加速趋势；Ara2 用来看真实 RVV RTL 上的硬件瓶颈；最后再决定后续 RVV-based extension 应该加速 modular arithmetic、data movement，还是某种复合 dataflow。

当前阶段的结论是：Ara2 已经可以作为我们未扩展 RVV 硬件 baseline。Barrett 结果说明 arithmetic kernel 在 RVV 上是稳定有效的，但它只是第一类证据。后续重点要继续分析 MatVec-like、EvalRotate-like、EvalMult-like、TFHE bootstrap-like，尤其是看 data movement、permutation、moddown 和 keyswitch 这些复合路径是否比单独模乘更值得做硬件扩展。

## 11. PPT 提纲

如果要拆成 slides，可以这样安排。

### Slide 1：标题

```text
Ara2 开源 RVV 架构与 FHE 加速应用
从软件 RVV 优化到 RTL 硬件 baseline
```

### Slide 2：前期工作回顾

- OpenFHE/FHE 热点识别；
- RVV kernel：Barrett、modadd、poly MAC、NTT、automorphism；
- gem5 中验证 scalar vs RVV；
- 问题：后续要谈硬件扩展，需要 RTL 级 baseline。

### Slide 3：为什么需要 Ara2

- gem5 是抽象模型；
- Ara2 是开源 RVV RTL；
- 能观察 vector lane、VRF、VLSU、mask、dispatcher 等成本；
- 适合做未扩展 RVV hardware baseline。

### Slide 4：Ara2 和 OpenFHE/gem5 的关系

```text
OpenFHE / gem5：看软件接口收益
Ara2 RTL：看硬件结构瓶颈
```

强调：

- Ara2 不直接跑完整 OpenFHE C++ 接口；
- 而是把接口背后的 kernel/dataflow 拆成 `*-like` workload。

### Slide 5：Ara2 workload 构造方法

```text
FHE 算子
  → kernel/dataflow 拆解
  → scalar reference + RVV kernel
  → Ara bare-metal app
  → correctness + cycle
```

### Slide 6：Barrett benchmark

- `out[i] = a[i] * b[i] mod q`
- `N=4096, q≈50bit, VLEN=512`
- 主要指令：`vmulhu/vmul/shift/or/sub/mask-sub`
- 主要压力：lane-local arithmetic。

### Slide 7：Barrett 结果

| 平台 | scalar cyc/e | RVV cyc/e | speedup |
|---|---:|---:|---:|
| gem5 | 29.7 | 4.5 | 6.5x |
| Ara2 RTL | 143.8 | 20.4 | 7.05x |

结论：

> 绝对 cycle 不直接对齐，但 RVV 加速趋势一致。

### Slide 8：Barrett 对扩展的启发

- 可能方向：lane-local modular multiply / modular reduction assist；
- 但不能只凭 Barrett 决定扩展；
- 还要看端到端占比和其他瓶颈。

### Slide 9：MatVec-like 怎么在 Ara2 里实现

```text
for giant:
    inner = 0
    for baby:
        rot = automorph(ct)
        inner += diag * rot
    tmp = automorph(inner)
    result += tmp
```

组件：

- `automorph_precomp_rvv`
- `poly_mac_rvv`
- `modadd_rvv_u64`

### Slide 10：为什么 MatVec-like 重要

- 比 Barrett 更接近复合 FHE workload；
- 同时包含 rotation/permutation、modular arithmetic、accumulation；
- 用来判断 MatVec 的瓶颈是 arithmetic 还是 data movement。

### Slide 11：更多 Ara2 workload

- EvalMult(ct,pt)-like：NTT butterfly + poly MAC；
- EvalRotate-like：automorphism + copy/layout + FastKS + moddown；
- TFHE bootstrap-like：后续分析对象。

### Slide 12：当前结论与下一步

当前结论：

- Ara2 可作为未扩展 RVV hardware baseline；
- Barrett 证明 FHE arithmetic kernel 适合 RVV；
- 完整 workload 还必须看 data movement / permutation / moddown / keyswitch。

下一步：

- 逐项分析 Ara2 benchmark；
- 对比 gem5 与 Ara2 趋势；
- 决定 extension 优先方向。

