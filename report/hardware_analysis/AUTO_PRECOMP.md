# Ara2 Benchmark 分析 3：Automorphism Precomp Gather

日期：2026-07-10

本文分析第三个基础测试：

```text
fhe_auto_precomp
```

它对应当前软件主线里真正接入 OpenFHE 的 automorphism 实现：使用 OpenFHE 已经生成好的 `precomp[]` 表，直接做 indexed gather。它不是 2D HFAuto，也不是完整 EvalRotate；它只测 rotation / automorphism 中最基础的数据重排 kernel。

## 1. 这个测试测了什么

Ara 入口：

```text
external_repos/ara/apps/fhe_auto_precomp/main.c
external_repos/ara/apps/fhe_auto_precomp/kernel/auto_precomp.c
external_repos/ara/apps/fhe_auto_precomp/script/gen_data.py
```

输入参数：

```text
N = 4096
k = 257
VLEN = 512
config = 2_lanes_512
```

计算结构非常简单：

```text
for j in [0, N):
    dst[j] = src[precomp[j]]
```

其中：

- `precomp[]` 是 uint32 索引表；
- `src[]` 是输入多项式；
- `dst[]` 是输出多项式；
- `precomp[j] = (j * k^{-1}) mod N`。

RVV 版本的核心指令序列是：

```text
vle32(precomp)       # 连续读索引
vzext               # uint32 -> uint64
vsll 3              # index -> byte offset
vloxei64(src, off)  # indexed gather load
vse64(dst)          # 连续写
```

所以这个测试主要测：

- indexed gather load；
- precomp 表的连续读取；
- dst 的 unit-stride store；
- VLSU 地址生成；
- VRF 中索引向量和数据向量的读写。

它基本不测：

- modular arithmetic；
- multiply / reduction；
- NTT butterfly；
- in-register `vrgather` shuffle。

## 2. Ara RTL 结果

日志：

```text
hardware_baseline/logs/ara_small_20260709_213648/run_fhe_auto_precomp.log
```

结果：

| 项目 | cycles |
|---|---:|
| scalar-sw-cycles | 100455 |
| sw-cycles | 26694 |
| hw-cycles | 26635 |

按 `N=4096` 折算：

| 项目 | cycles / element |
|---|---:|
| scalar | 24.5 |
| RVV | 6.5 |

Ara 上这个 precomp gather 的 RVV 相对 scalar 加速约：

```text
100455 / 26694 = 3.76x
```

另外还有一个 `fhe_auto_precomp_gem5_like` 版本，结果几乎一致：

```text
scalar-sw-cycles = 99836
sw-cycles        = 26656
hw-cycles        = 26659 / 26630
```

这说明 Ara 侧这个 kernel 的结果比较稳定，不是单次偶然值。

## 3. 和 gem5 / 软件结果怎么对照

gem5 里已有 standalone automorph 结果：

```text
results/pre_extension_baseline_2026_07/logs/automorph_run.log
```

其中 `N=4096, k=257`：

| 平台/测试 | scalar | RVV | speedup |
|---|---:|---:|---:|
| gem5 `bench_automorph` | 86031 | 2522 | 34.1x |
| Ara `fhe_auto_precomp` | 100455 | 26635 | 3.76x |

这里不能直接把 speedup 视为矛盾，因为两个测试和平台不完全等价：

- gem5 是抽象 RVV timing，indexed memory 和真实 VLSU 成本未必和 Ara 一致；
- Ara 是 RTL，`vloxei64` 会体现更多真实地址生成、VLSU、VRF、dispatch 成本；
- gem5 的 standalone automorph 结果是 best-of 多组 `k`，Ara 是 bare-metal 单次；
- Ara 的 indexed gather 在真实 RTL 中比 gem5 抽象模型更贵，是合理现象。

但两边有一个共同结论：

> precomp automorphism gather 可以被 RVV 加速，但它的 Ara RTL 收益明显低于 gem5 microbench 显示的理想收益。

这件事很重要。它说明：如果一个优化高度依赖 indexed gather / memory path，那么 gem5 上的理想化收益可能会比真实 RTL 更乐观。Ara 在这里提供了比 gem5 更有硬件意义的约束。

## 4. 它在 CKKS / FHE 结构里的位置

Automorphism 是 CKKS rotation 的必要组成部分。CKKS slot rotation 通常会触发：

```text
AutomorphismTransform
KeySwitch
```

在 MatVec / BSGS 里，rotation 会被大量调用，所以 automorphism 从算法结构上看很重要。

不过当前软件主线里要特别区分两件事：

1. `automorph_precomp_rvv` 是当前 OpenFHE 集成版本；
2. 2D HFAuto 是另一个 standalone 尝试，不是当前主线使用的版本。

这篇报告只讨论第一个，也就是：

```text
dst[j] = src[precomp[j]]
```

在早期阶段，automorphism 曾经被认为可能是 EvalRotate 的主要瓶颈。但后续 profile 已经修正了这个认识。在一次 key switch / rotate profile 中：

```text
Automorphism gather: 35,391 cycles, 0.5%
```

这说明，在当前软件主线和当前参数下，automorphism precomp gather 不是 EvalRotate 的主要瓶颈。真正更重的是 NTT、Barrett、ApproxSwitchCRT、以及未插桩的 dataflow / copy / object overhead。

所以它的定位应该是：

> Automorphism precomp gather 是 rotation 必需的 data movement kernel，但在当前已优化软件主线里，它不是端到端最大瓶颈。

## 5. 放到 RVV 硬件架构里看

从 Ara2 角度看，`fhe_auto_precomp` 和前两个 arithmetic kernel 很不一样。

Barrett 和 NTT butterfly 主要是在 lane 内做 arithmetic；`fhe_auto_precomp` 的核心是 indexed memory：

```text
precomp[j] -> byte offset -> src[offset] -> dst[j]
```

硬件压力主要落在：

- VLSU 的 indexed load；
- address generation；
- `precomp[]` 连续读取；
- `src[]` 非连续读取；
- `dst[]` 连续写；
- VRF 中 index vector / offset vector / data vector 的传递。

它不主要落在：

- lane multiplier；
- modular reduction datapath；
- mask compare；
- butterfly add/sub。

也就是说，它更像一个 memory/data-movement kernel，而不是 compute kernel。

还要注意：这里不是 `vrgather` 这种寄存器内重排。它用的是：

```text
vloxei64
```

也就是按索引从 memory 中 gather。对于 `N=4096`，`src` 大约 32 KB，理论上可能落在 L1/近端缓存范围内；但即便数据能缓存，indexed load 也仍然要付出地址生成、请求组织、返回数据重组等代价。Ara 上 6.5 cycles/element 的结果，反映的就是这类真实 VLSU 成本。

这和 gem5 的巨大 speedup 差异一起看，给出一个重要架构信号：

> 对 indexed gather 类 kernel，RTL 级 VLSU 行为比抽象 RVV timing 更关键。后续如果考虑 data-movement extension，不能只看 gem5 的理想化 cycle。

## 6. 初步 bound 判断

`fhe_auto_precomp` 更接近 memory / indexed-load bound，而不是 arithmetic-bound。

每个元素的显式数据搬运大致是：

```text
load precomp[j]   4 bytes
load src[idx]     8 bytes, indexed
store dst[j]      8 bytes, unit-stride
--------------------------
合计约 20 bytes / element
```

每个元素的计算只有：

- uint32 index zero extend；
- shift left 3 得到 byte offset；
- indexed load；
- store。

没有模乘、模约减、长 arithmetic dependency chain。因此它的性能主要不取决于 multiplier 或 ALU，而取决于 indexed memory path 的吞吐。

和前两个基础测试对照：

| app | RVV hw-cycles | unit cycles |
|---|---:|---:|
| `fhe_auto_precomp` | 26635 | 6.5 cyc/element |
| `fhe_barrett` | 83457 | 20.4 cyc/element |
| `fhe_ntt_bfly` | 83467 | 20.4 cyc/pair |

这个表说明：

- 单独看一次 `N=4096`，precomp gather 比 Barrett / NTT butterfly 轻；
- 但它的性质不同，不能用 arithmetic extension 去解决；
- 如果 workload 中 rotation 次数很大，indexed gather 仍可能形成累计开销；
- 当前 profile 显示它在 EvalRotate 中占比很小，所以它不是第一优先级瓶颈。

所以 bound 判断是：

> `fhe_auto_precomp` 是 data-movement-side baseline。它证明 Ara 可以支持 RVV indexed gather，但真实 RTL 上 gather 的收益没有 gem5 那么夸张；不过在当前端到端 profile 里，它还不足以单独支撑一个高优先级 ISA 扩展方向。

## 7. 对后续 ISA / 硬件扩展的启发

这个测试给出的扩展方向不是 modular arithmetic，而是：

```text
indexed gather / permutation / layout movement support
```

潜在收益来源包括：

- 提高 indexed load 的吞吐；
- 降低地址生成成本；
- 优化小范围 gather 的缓存/银行冲突行为；
- 支持更高效的 permutation table consumption；
- 针对 repeated automorphism / rotation 做预取或专用 layout。

但当前还不能把它作为主扩展目标。原因很直接：

- Ara 上它确实比 scalar 快，约 3.76x；
- 但 absolute cost 只有 26,635 cycles，低于 Barrett / NTT / copy_layout / moddown；
- 软件 profile 中 Automorphism gather 只占 EvalRotate 约 0.5%；
- 当前主瓶颈更像是在 keyswitch dataflow、ApproxModDown、copy/layout、NTT/Barrett 组合路径。

因此更合理的结论是：

> Automorphism precomp gather 是 data-movement extension 的观察点，但不是当前最强的扩展理由。它应该和 `copy_layout`、2D HFAuto、EvalRotate-like 一起看，而不能单独拿出来讲成最大创新点。

## 8. 和 Barrett / NTT Butterfly 的关系

前三个基础测试可以形成一个清晰对照：

| app | 类型 | 主要压力 | Ara RVV unit cost |
|---|---|---|---:|
| `fhe_barrett` | modular arithmetic | lane multiply/reduction | 20.4 cyc/element |
| `fhe_ntt_bfly` | transform arithmetic | multiply + add/sub + stores | 20.4 cyc/pair |
| `fhe_auto_precomp` | indexed data movement | VLSU indexed gather | 6.5 cyc/element |

这说明我们现在已经有了三类基础 baseline：

1. arithmetic reduction；
2. transform butterfly；
3. indexed gather / data movement。

接下来继续分析 `copy_layout`、`moddown_step`、`fastks_inner` 时，就可以判断端到端瓶颈更偏向哪一类。

## 9. 当前结论

第三项分析的结论：

1. `fhe_auto_precomp` 是当前软件主线对应的 automorphism kernel，不是 2D HFAuto。
2. Ara 上 RVV 相对 scalar 加速约 3.76x，单位成本约 6.5 cycles/element。
3. 它主要压 VLSU indexed gather 和 data movement，不压 lane-local modular arithmetic。
4. gem5 中 automorph microbench 的 speedup 远高于 Ara，说明 indexed gather 类 kernel 必须看 RTL，不宜只信抽象模型。
5. 当前 profile 显示 Automorphism gather 在 EvalRotate 中占比很小，所以它是重要观察点，但不是当前最有说服力的硬件扩展主目标。
