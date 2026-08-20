# Ara2 Benchmark 分析 2：NTT Butterfly

日期：2026-07-10

> 2026-07-11 修正说明：
>
> 这个测试现在应降级为 **NTT butterfly arithmetic sanity check**，不能作为“完整 NTT RVV baseline”，也不能代表软件部分实际使用的 KL/Pease NTT 算法。
>
> 原因很简单：软件部分真正有意义的是完整 NTT/INTT 的 stage-level 向量化，包括 Korn-Lambiote / Pease 这类为 RVV 设计的数据布局和调度；而 `fhe_ntt_bfly` 只是把一批互相独立的 butterfly pair 拿出来做 Shoup 乘法和加减。它没有体现完整 NTT 的 stage 调度、twiddle 访问、跨 stage 数据布局、小 stage 向量利用率，也没有体现我们软件实现里更适合 RVV 的 NTT 算法。
>
> 因此，本文后续结论只能用于理解“单个 butterfly arithmetic pattern 在 Ara 上的成本”，不能用于支撑“NTT 作为硬件扩展主方向”。

本文分析第二个基础测试：

```text
fhe_ntt_bfly
```

它不是完整 NTT，而是 NTT 中的一个 butterfly arithmetic microkernel。分析它的目的，只能是把 Barrett 之外的另一个基础 arithmetic pattern 拿出来看清楚：在 FHE 里，NTT 的局部 butterfly 包含 twiddle multiplication、模加、模减和两路输出。

但它不是完整 NTT benchmark。这个区别很重要。

## 1. 这个测试测了什么

Ara 入口：

```text
external_repos/ara/apps/fhe_ntt_bfly/main.c
external_repos/ara/apps/fhe_ntt_bfly/kernel/ntt_bfly.c
external_repos/ara/apps/fhe_ntt_bfly/script/gen_data.py
```

输入参数：

```text
pairs = 4096
q = 1125899906842597    # q ~ 50 bit
VLEN = 512
config = 2_lanes_512
```

每一对 butterfly 的计算结构是：

```text
wv  = v * w mod q      # Shoup precompute: wp = floor(w * 2^64 / q)
out0 = u + wv mod q
out1 = u - wv mod q
```

也就是说，单个 pair 的输入输出是：

```text
input : u[i], v[i], w[i], wp[i]
output: out0[i], out1[i]
```

其中 `w` 是 twiddle factor，`wp` 是 Shoup precompute。这个测试先运行 scalar reference，再运行 RVV kernel，最后比较两路输出。

需要强调一点：

> `fhe_ntt_bfly` 不是完整 forward NTT / inverse NTT。它只测完整 NTT 里一层或者一批 butterfly 的核心计算结构。

因此它只适合回答“butterfly arithmetic 本身在 Ara 上是什么成本”，不能代表完整 NTT 的所有成本，也不能代表我们软件部分真正用的 RVV NTT 算法。

完整 NTT 至少还包含：

- stage 调度；
- twiddle table 访问；
- 跨 stage 数据布局；
- forward / inverse 的不同 layout；
- small-stage vector utilization；
- KL / Pease 这类专门面向 RVV 的算法选择。

这些才是软件部分 NTT 优化的核心。`fhe_ntt_bfly` 没有覆盖这些内容。

## 2. Ara RTL 结果

日志：

```text
hardware_baseline/logs/ara_small_20260709_213648/run_fhe_ntt_bfly.log
```

结果：

| 项目 | cycles |
|---|---:|
| scalar-sw-cycles | 256339 |
| sw-cycles | 83516 |
| hw-cycles | 83467 |

按 `pairs=4096` 折算：

| 项目 | cycles / pair |
|---|---:|
| scalar | 62.6 |
| RVV | 20.4 |

Ara 上这个 standalone butterfly 的 RVV 相对 scalar 加速约：

```text
256339 / 83516 = 3.07x
```

`sw-cycles=83516` 和 `hw-cycles=83467` 非常接近，说明 timer 口径稳定；后续仍使用 `hw-cycles`。

## 3. 和 gem5 / 软件结果怎么对照

这里不能像 Barrett 那样做完全一一对应。更准确地说，它只能做很弱的对照。原因是：

- Ara 的 `fhe_ntt_bfly` 是一批 butterfly pair；
- gem5 软件报告里的 NTT 数字是完整 NTT；
- 完整 NTT 包含多层 butterfly、twiddle table 访问、layout、forward/inverse 差异；
- 软件部分实际使用的是完整 NTT/INTT RVV 算法，不是独立 butterfly pair；
- Ara 这个测试没有覆盖 Korn-Lambiote / Pease NTT 的 stage-level 数据布局；
- 它也没有体现完整 NTT 中“为什么这个算法更适合 RVV”的关键点。

已有 gem5 软件结论是：

| N | 干净 scalar | RVV | speedup |
|---|---:|---:|---:|
| NTT(1024) | 47,001 | 6,678 | 7.04x |
| NTT(4096) | 213,981 | 31,849 | 6.72x |

这些数字来自软件阶段修正后的 NTT baseline。它证明完整 NTT 在 gem5 中确实能被 RVV 显著加速。

Ara 的 `fhe_ntt_bfly` 给出的不是完整 NTT speedup，只是更底层的局部证据：

> 只看 butterfly arithmetic 这一块，Ara 上 RVV 也能给出稳定加速，但加速比约 3.07x，低于完整 NTT 在 gem5 里的 6-7x。

这个差异不矛盾，但也说明这个测试的解释力很弱。完整 NTT 的 RVV 实现不是简单把一个普通 scalar butterfly 循环向量化，而是用了针对 NTT stage 的向量化算法，例如软件报告中提到的 Korn-Lambiote butterfly network 和 Pease layout。那些算法会尽量让每个 stage 满 `vl=8`，减少小 stage 退化。

而 Ara 这个 microkernel 只是直接测一批独立 butterfly pair，所以它更像“局部 butterfly 算术成本”，不是完整 NTT 算法的性能上限，也不是完整 NTT 的硬件 baseline。

## 4. 它在 CKKS / TFHE 结构里的位置

NTT butterfly 是 FHE 里非常基础的结构。CKKS 和 TFHE 都大量依赖 NTT 域计算。

但在本项目的硬件扩展叙事里，这个测试不能承担太多重量。因为我们真正关心的是：

```text
完整 NTT/INTT 在 RVV 上的 stage-level 行为
```

而不是一批脱离 stage 的 butterfly pair。

在 CKKS 中，它主要出现在：

- `EvalMult(ct, pt)` / `EvalMult(ct, ct)` 的 forward NTT 和 inverse NTT；
- ciphertext/plaintext 进入 evaluation format 的转换；
- keyswitch 和 rescale / basis conversion 相关路径中对多项式格式的转换；
- MatVec 中大量 rotate/multiply/add 组合的底层 NTT 支撑。

在 TFHE 中，它主要出现在：

- blind rotation / external product 前后的 NTT/INTT；
- gadget decomposition 后数字多项式进入 NTT 域；
- bootstrapping 中大量重复的 polynomial multiplication。

软件阶段的 profile 里，CKKS rotate / keyswitch 路径中 NTT 是明确的叶子热点。例如一次 profile 中：

```text
NTT (fwd+inv): 1,264,795 cycles, 18.0%
```

这说明 NTT 不是一个边缘 kernel。它是 FHE 里反复出现的格式转换和多项式乘法支撑件。Barrett 是点乘里的模乘基础件，NTT butterfly 则是 transform 里的结构基础件。

## 5. 放到 RVV 硬件架构里看

这个 kernel 的 RVV 指令序列比 Barrett 更能体现 NTT 的结构特征。每一批 `vl` 个 pair，大致要做：

```text
vle64(u)
vle64(v)
vle64(w)
vle64(wp)

vmulhu(v, wp)          # qhat
vmul(v, w)             # v*w low
vmul(qhat, q)
vsub                   # Shoup reduction
compare + masked sub   # wv >= q ? wv -= q

vadd(u, wv)
compare + masked sub   # out0 mod q

vsub(u, wv)
compare + masked add   # out1 mod q

vse64(out0)
vse64(out1)
```

和 Barrett 相比，它少了一部分 Barrett reduction 的 shift/or 链，但多了：

- `u` 输入；
- `w/wp` twiddle 输入；
- `out0/out1` 两路输出；
- butterfly add/sub；
- underflow correction。

所以它在 Ara2 里主要消耗：

- VLSU 的 unit-stride 多流 load/store；
- VRF 对 `u/v/w/wp/q/qhat/wv/out0/out1` 的读写；
- lane 内 integer multiply / high multiply；
- lane 内 add/sub；
- mask compare 与 masked add/sub；
- dispatcher/sequencer 对较长 vector arithmetic 序列的调度。

它暂时不主要消耗：

- SLDU；
- general permutation；
- indexed gather/scatter；
- 完整 NTT stage 间 layout transform。

这个“不主要消耗”要特别小心。对 `fhe_ntt_bfly` 是这样，不代表完整 NTT 也是这样。完整 NTT 可能会因为算法和布局引入 stride store、特殊 stage 排列、twiddle table 访问模式，甚至小 stage 的向量利用率问题。也就是说：

> `fhe_ntt_bfly` 证明的是 butterfly arithmetic 在 lane 内是否健康；它不能覆盖完整 NTT 的 layout 和 stage scheduling 问题。

从 Ara 结果看，RVV butterfly 每 pair 约 `20.4 cycles`，几乎和 `fhe_barrett` 每 element 的 `20.4 cycles` 一样。这一点很有意思：虽然 butterfly 比 Barrett 的输入输出更多，但它的 reduction 逻辑比完整 Barrett VV 少一些，两边在当前 Ara 配置下最终落到相近成本。这说明对 Ara2 来说，基础 modular arithmetic kernel 的单位成本大概已经进入同一个量级。

## 6. 初步 bound 判断

`fhe_ntt_bfly` 仍然更接近 arithmetic-bound，但它比 Barrett 更靠近 memory/arithmetic mixed kernel。

每个 pair 的显式数据搬运大致是：

```text
load u[i]       8 bytes
load v[i]       8 bytes
load w[i]       8 bytes
load wp[i]      8 bytes
store out0[i]   8 bytes
store out1[i]   8 bytes
-----------------------
合计约 48 bytes / pair
```

每个 pair 的计算包括：

- Shoup 模乘：`vmulhu + vmul + vmul + sub + conditional subtract`；
- butterfly 加法：`u + wv` 和 correction；
- butterfly 减法：`u - wv` 和 underflow correction。

所以它的算术密度低于 Barrett：Barrett 是 24 bytes / element 加一长串 reduction；NTT butterfly 是 48 bytes / pair 加一段 Shoup reduction 和两路 add/sub。换句话说，`fhe_ntt_bfly` 虽然仍然有明显 arithmetic 成分，但 VLSU 和 VRF 的压力比 Barrett 更高。

这能解释两个现象：

1. RVV 加速比只有约 3.07x，低于 Barrett 的约 7.05x。
2. RVV absolute cycles 和 Barrett 几乎一样，都是约 83k cycles。

第一个现象说明 butterfly 的 scalar reference 本来就没有 Barrett scalar 那么重；它每 pair 的 scalar 成本约 `62.6 cycles`，而 Barrett scalar 每 element 约 `143.8 cycles`。所以同样降到约 `20 cycles` 左右时，Barrett 的 speedup 更大。

第二个现象说明，在 RVV 路径里，二者都被压缩到了 Ara lane-local arithmetic + VRF/VLSU 的基础吞吐附近。Barrett 的 reduction 链更长，butterfly 的 load/store 更多，最后在当前规模下形成相似的总成本。

因此，对架构师来说，`fhe_ntt_bfly` 的 bound 判断应该这样理解：

1. 它不是纯 memory benchmark：核心仍然是 modular arithmetic 和 butterfly add/sub。
2. 它比 Barrett 更能代表 NTT 中“算术 + 多流数据”的混合压力。
3. 它不能代表完整 NTT 的所有问题：完整 NTT 还需要额外分析 stage-level layout、twiddle 访问、stride store、small-stage vector utilization。
4. 如果后续做 modular multiply/reduction assist，NTT butterfly 会受益，但受益不会只由乘法单元决定，还会受 twiddle load、VRF 端口、两路 store 和 stage 调度限制。

## 7. 对后续 ISA / 硬件扩展的启发

`fhe_ntt_bfly` 给出的扩展方向比 Barrett 稍微复杂。

Barrett 指向的是：

```text
lane-local modular multiply / modular reduction assist
```

NTT butterfly 在这个基础上进一步指向：

```text
modular multiply + butterfly add/sub fused pattern
```

也就是说，可能的硬件想象不只是加速 `v * w mod q`，还可以考虑更贴近 NTT 的 fused butterfly primitive：

```text
input : u, v, w, wp, q
output: u + v*w mod q, u - v*w mod q
```

这种 fused primitive 的潜在收益包括：

- 减少 Shoup 模乘和 add/sub correction 之间的中间寄存器流量；
- 减少显式 vector 指令条数；
- 减少 mask compare / masked add/sub 的调度开销；
- 让 NTT stage 的核心操作更接近一个硬件支持的 vector micro-op 序列。

但它也有明显风险：

- 完整 NTT 的性能不只由单个 butterfly 决定；
- 如果 stage layout 或 twiddle 访问才是瓶颈，fused butterfly 的收益会被稀释；
- fused butterfly 比单纯 modular multiply 更专用，面积和 ISA 复杂度更难 justify；
- CKKS 和 TFHE 的 N、q、twiddle 表组织不同，指令语义要足够通用才值得做。

因此，当前不能直接得出“应该做 NTT butterfly 指令”。更稳的结论是：

> NTT butterfly 是 arithmetic-side extension 的第二个候选证据。它说明 FHE 的 transform 路径也落在 RVV lane-local modular arithmetic 上，但完整 NTT 还需要单独分析 layout/stage 层面的硬件成本。

## 8. 和 Barrett 的关系

把前两项基础测试放在一起看：

| app | scalar cycles | RVV hw-cycles | speedup | RVV cycles/unit |
|---|---:|---:|---:|---:|
| `fhe_barrett` | 588915 | 83457 | 7.05x | 20.4 cyc/element |
| `fhe_ntt_bfly` | 256339 | 83467 | 3.07x | 20.4 cyc/pair |

这个对照给出三个判断：

1. RVV 路径下，基础 modular arithmetic kernel 的单位成本在 Ara2 上已经收敛到相近量级。
2. speedup 差异主要来自 scalar baseline 的不同，而不是 RVV 路径完全不同。
3. Barrett 更适合说明“模乘/约减链条很长，RVV 能压缩”；NTT butterfly 更适合说明“FHE transform 路径不是纯模乘，还包含多输入、多输出、twiddle 和 add/sub correction”。

所以后续分析不能把 `fhe_ntt_bfly` 当成和 Barrett 同等可信的“完整路径证据”。Barrett 本身就是独立的 pointwise modular multiply/reduction pattern；而 NTT 的关键在完整 transform 算法。`fhe_ntt_bfly` 只能说明 transform 中局部 arithmetic substrate 的成本。

## 9. 当前结论

第二项分析修正后的结论：

1. `fhe_ntt_bfly` 只能算 NTT butterfly arithmetic sanity check，不是完整 NTT baseline。
2. Ara 上 RVV butterfly 相对 scalar 加速约 3.07x，RVV 单位成本约 20.4 cycles/pair。
3. 它和 Barrett 在 RVV absolute cost 上几乎同量级，只能说明局部 lane-local modular arithmetic 进入相似吞吐区间。
4. 从硬件结构看，它主要压 lane-local multiply/add/sub、mask correction、VRF 和 unit-stride VLSU，不直接压完整 NTT 的 permutation/layout。
5. 对 ISA / 硬件扩展来说，它不能作为 NTT 方向的主证据。完整 NTT 是否值得做 fused butterfly 或其他支持，必须重新基于真实 RVV NTT 算法、stage layout、twiddle access 和端到端占比来判断。

当前建议：

> 后续总览里应把 `fhe_ntt_bfly` 降级为低优先级 sanity benchmark。真正要分析 NTT 硬件意义，应重新移植或构造软件部分实际使用的完整 RVV NTT/INTT，而不是继续围绕这个独立 butterfly 测试做结论。
