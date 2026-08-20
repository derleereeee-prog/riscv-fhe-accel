# Ara2 Benchmark 分析 7：EvalAdd-like Composite

日期：2026-07-10

本文分析第七个测试：

```text
fhe_evaladd_like
```

它和 `fhe_modadd_direct` 的区别是：`fhe_modadd_direct` 只测一条数组上的 add/sub microkernel，而 `fhe_evaladd_like` 把这个操作扩展成多 tower 的 CKKS EvalAdd-like 结构。

也就是说，它不是新的数学 kernel，而是用来回答：

> 当简单 ModAdd 被放回 DCRT 多 limb / 多 tower 结构里，Ara2 上的成本是什么样子？

## 1. 这个测试测了什么

Ara 入口：

```text
external_repos/ara/apps/fhe_evaladd_like/main.c
external_repos/ara/apps/fhe_evaladd_like/kernel/evaladd_like.c
pmul/modadd_rvv.c
```

当前有效结果来自轻量配置：

```text
N = 1024
towers = 7
reps = 8
q = 2013265921
VLEN = 512
config = 2_lanes_512
```

数据结构是：

```text
a[7][1024]
b[7][1024]
out[7][1024]
```

每一轮执行：

```text
for t in towers:
  out[t] = a[t] + b[t] mod q
```

总 modular add 元素数为：

```text
1024 * 7 * 8 = 57344
```

RVV 内核仍然是已有的：

```text
modadd_rvv_u64
```

因此这个测试的核心不是新指令序列，而是多 tower EvalAdd-like 数据组织带来的循环结构和连续内存访问成本。

## 2. Ara RTL 结果

日志：

```text
hardware_baseline/logs/ara_small_light_20260709_224718/run_fhe_evaladd_like.log
```

结果：

| 项目 | cycles |
|---|---:|
| scalar-sw-cycles | 1380176 |
| sw-cycles | 253883 |
| hw-cycles | 253752 |

按 modular add element 折算：

| 项目 | cycles / element |
|---|---:|
| scalar | 24.07 |
| RVV | 4.43 |

Ara 上 RVV 相对 scalar 的加速约为：

```text
1380176 / 253883 = 5.44x
```

这个数和 `fhe_modadd_direct` 非常接近：

```text
fhe_modadd_direct: 4.41 cycles / modular add-or-sub op
fhe_evaladd_like:  4.43 cycles / modular add element
```

这说明在当前 synthetic 结构里，多 tower 外层循环没有显著改变 ModAdd 的基本硬件性质。每个 tower 内部仍然是规则连续数组，RVV 可以稳定发挥。

## 3. 和 gem5 / 软件结果怎么对照

gem5 软件结果里，EvalAdd 是一个已经比较清楚的 case。

之前结果显示：

```text
pure scalar:      740685 cycles
auto-vectorized:  157704 cycles
hand RVV:         159301 cycles
```

它的核心结论是：

> EvalAdd 是规则 elementwise workload，自动向量化和手写 RVV 已经几乎打平。

Ara 的 `fhe_evaladd_like` 与这个结论一致。它说明：

- EvalAdd-like 结构可以稳定被 RVV 加速；
- 但这种加速来自 RVV 已有能力，而不是需要特殊 FHE 硬件；
- 多 tower 结构本身没有让问题变成 gather/permutation 或复杂 modular reduction。

这里仍然要注意：Ara synthetic 版本没有完整 OpenFHE 对象层开销，例如：

- ciphertext / DCRTPoly 对象访问；
- iterator / vector 容器开销；
- 临时对象构造；
- allocator 行为；
- CryptoContext 调度。

所以 Ara 的 `fhe_evaladd_like` 主要对应 EvalAdd 的核心 coefficient loop，而不是完整 OpenFHE API 调用成本。

## 4. 它在 CKKS / FHE 结构里的位置

EvalAdd 是 CKKS 中最简单的一类同态操作。结构上大致是：

```text
for each ciphertext component:
  for each RNS tower:
    for each coefficient:
      c = a + b mod q
```

如果只看 coefficient loop，它没有：

- NTT；
- automorphism；
- keyswitch；
- basis extension；
- rescale；
- moddown；
- permutation；
- ciphertext-plaintext multiplication。

所以 EvalAdd 通常不是 CKKS 加速论文里最有说服力的硬件扩展目标。它更像是一个 sanity baseline：

> 如果连 EvalAdd 这种规则 elementwise 操作都跑不好，那 RVV baseline 有问题；但如果它跑得好，也不能说明复杂 FHE workload 已经解决。

在我们的研究叙事里，EvalAdd-like 的作用应该是边界条件：

- 它证明 RVV 对简单 elementwise FHE 操作已经足够自然；
- 它帮助我们排除“所有 FHE 操作都需要新指令”的错误叙事；
- 它让后续重点更自然地落到 EvalRotate / keyswitch / ModDown / permutation / layout movement 上。

## 5. 放到 RVV 硬件架构里看

`fhe_evaladd_like` 的硬件压力和 `fhe_modadd_direct` 基本一致：

- unit-stride load `a[t]`；
- unit-stride load `b[t]`；
- vector add；
- vector subtract q；
- vector unsigned min correction；
- unit-stride store `out[t]`。

它使用 LMUL=m4 的 `modadd_rvv_u64`，在 VLEN=512 时一次可以处理较多 64-bit 元素。

它不使用：

- vector multiply；
- vector multiply-high；
- indexed load；
- scatter；
- shuffle/permutation；
- long NTT dependency chain。

所以它的 bound 类型可以写成：

> memory + simple vector ALU bound，且 RVV 表达非常直接。

如果未来在真实 OpenFHE EvalAdd 中看到比这个高很多的开销，优先怀疑的应该不是 Ara lane arithmetic，而是：

- 对象层开销；
- 数据不连续；
- 多组件/多 tower 调度；
- 编译器是否成功向量化；
- cache/memory 行为。

## 6. 对硬件扩展的启发

EvalAdd-like 给硬件扩展的启发主要是“负向筛选”。

它告诉我们：

- 对于连续、多 tower、逐元素模加，RVV baseline 已经合理；
- 新 ISA 扩展如果只优化 ModAdd，很难讲出足够强的 FHE-specific 创新；
- EvalAdd 的性能更适合通过软件布局、编译器向量化、memory locality 来保证；
- 真正值得继续分析的是那些 RVV 表达不够便宜的结构，比如 Barrett reduction chain、ApproxModDown、FastKS accumulation、indexed gather/permutation、copy/layout 组合开销。

这对研究计划很有用。我们不是为了做硬件扩展而做硬件扩展，而是要证明：

> 简单 elementwise 部分 RVV 已经覆盖；剩下的瓶颈集中在更复杂的 keyswitch/dataflow/modular-reduction 结构上。

只有这样，后续 RVV-based extension 的动机才不会显得武断。

## 7. 当前结论

`fhe_evaladd_like` 是 EvalAdd 的多 tower synthetic baseline。

结论如下：

- Ara 上 RVV 相对 scalar 约 5.44x；
- 按元素看，RVV 成本约 4.43 cycles / modular add element；
- 这个结果和 `fhe_modadd_direct` 高度一致，说明多 tower 外层结构没有改变其简单 elementwise 本质；
- gem5 软件结果也支持同一判断：EvalAdd 已经容易被自动向量化，手写 RVV 不提供明显额外优势；
- 因此 EvalAdd-like 应该作为对照 baseline，而不是后续 ISA extension 的主目标。

后续分析应该继续转向更接近瓶颈的对象：ApproxModDown、FastKS inner、SwitchCRTBasis、full NTT / EvalMult-like、以及 workload-level MatVec / TFHE bootstrap-like。
