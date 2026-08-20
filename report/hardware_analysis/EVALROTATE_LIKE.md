# Ara2 Benchmark 分析 12：EvalRotate-like Composite

日期：2026-07-10

本文分析第十二个测试：

```text
fhe_evalrotate_like
```

这是当前 Ara2 benchmark 里最接近 CKKS `EvalRotate` 主线的 composite。它不是完整 OpenFHE EvalRotate，但它把我们已经分析过的几个关键部件串在一起：

```text
automorph_precomp
copy/layout
FastKSCoreExt-like inner
ApproxModDown-like step
```

因此它的意义不是看某个 leaf kernel，而是观察：

> 当 EvalRotate / keyswitch 的几个关键数据流拼起来以后，Ara2 上 RVV 的收益会不会被稀释。

## 1. 这个测试测了什么

Ara 入口：

```text
external_repos/ara/apps/fhe_evalrotate_like/main.c
external_repos/ara/apps/fhe_evalrotate_like/kernel/evalrotate_like.c
```

当前有效结果使用：

```text
N = 4096
k = 257
digits = 2
towers = 2
sizeQ = 3
VLEN = 512
config = 2_lanes_512
```

测试分成四个 stage：

```text
1. automorph_precomp
2. copy_layout
3. fastks_inner
4. moddown_step
```

代码上对应：

```text
automorph_precomp_scalar / rvv
copy_layout_scalar / rvv
fastks_inner_scalar / rvv
moddown_step_scalar / rvv
```

每个 stage 完成后计算 checksum，最后比较 scalar 和 RVV 的 checksum 是否一致。

这说明它不是完整 OpenFHE EvalRotate，但它保留了 EvalRotate 中最关键的结构元素：

- automorphism / indexed permutation；
- keyswitch precompute 里的 layout movement；
- FastKSCoreExt-like digit/key accumulation；
- ApproxModDown-like modular arithmetic。

## 2. Ara RTL 结果

日志：

```text
hardware_baseline/logs/ara_evalrotate_n4096_20260709_103409/run_fhe_evalrotate_like.log
```

结果：

| 项目 | cycles |
|---|---:|
| scalar-sw-cycles | 3221141 |
| sw-cycles | 1779288 |
| hw-cycles | 1622455 |

按程序自身的 `sw-cycles` 计，Ara 上 RVV 相对 scalar 的加速约为：

```text
3221141 / 1779288 = 1.81x
```

按 testbench 的 `hw-cycles` 计，比例约为：

```text
3221141 / 1622455 = 1.99x
```

这里后续统一对比时应该优先沿用同一类计数口径。当前报告先记录两个数，不强行混用。

重要的是趋势：

> EvalRotate-like 组合后的 RVV 加速明显低于很多 leaf kernel。

比如前面几个单项：

| 测试 | Ara RVV 相对 scalar |
|---|---:|
| `fhe_barrett` | 约 7.05x |
| `fhe_auto_precomp` | 约 3.76x |
| `fhe_copy_layout` | 约 3.06x |
| `fhe_moddown_step` | 约 1.99x |
| `fhe_evalrotate_like` | 约 1.81x |

这说明当多个部件组合起来以后，整体收益会被最慢、最不规则、最难融合的部分限制。

## 3. 和 gem5 / 软件结果怎么对照

gem5 / 软件结果里，修正后的真实 CKKS EvalRotate 是：

```text
scalar: 20,848,532 cycles
RVV:     6,805,362 cycles
speedup: 3.06x
```

同时，keyswitch profile 显示 EvalRotate 的主要结构是：

```text
PrecomputeCore total       : 36.1%
FastKSCoreExt total        : 29.3%
2x ApproxModDown total     : 27.4%
Automorph                  : 0.5%
```

这个 profile 的关键结论是：

> EvalRotate 的大头不是 automorphism，而是 keyswitch 内部的数据流和 basis/moddown 路径。

Ara 的 `fhe_evalrotate_like` 和这个结论方向一致。它没有把 automorphism 当成唯一重点，而是显式包含：

- layout copy；
- FastKS-like accumulation；
- ModDown-like step。

但是两边不能直接比较 cycle 数，原因很明确：

- gem5 跑的是 OpenFHE 真实 EvalRotate；
- Ara 跑的是 synthetic composite；
- Ara 中 `fastks_inner` 是普通整数 MAC，不含 Barrett modular reduction；
- Ara 中 `sizeQ=3, digits=2, towers=2`，小于真实 CKKS keyswitch 常见规模；
- Ara 没有 OpenFHE 的 DCRTPoly 对象层、malloc/free、`SetElementAtIndex` 深拷贝；
- gem5 里的 NTT / SwitchCRT /完整 basis flow 没有被 Ara synthetic 全覆盖。

所以正确对照不是“cycle 数对齐”，而是“结构判断对齐”：

```text
EvalRotate 不是一个 automorph 问题；
它是 keyswitch dataflow + modular arithmetic + layout movement 的组合问题。
```

## 4. 它在 CKKS / MatVec 结构里的位置

CKKS MatVec 的 BSGS 主线里，EvalRotate 是最重要的操作之一：

```text
baby rotations
giant rotations
EvalMult(ct,pt)
EvalAdd
```

其中 rotation 的代价来自 EvalRotate，而 EvalRotate 的代价主要来自 keyswitch。

真实 EvalRotate 可以粗略写成：

```text
Automorphism
EvalKeySwitchPrecomputeCore
EvalFastKeySwitchCoreExt
EvalFastKeySwitchCore / ApproxModDown
```

Ara 的 `fhe_evalrotate_like` 对应这个结构的简化版：

```text
automorph_precomp
copy_layout
fastks_inner
moddown_step
```

这正好帮助我们避免一个错误方向：

> 不能因为 rotation 看起来像 permutation，就把硬件创新点只放在 shuffle / permutation unit 上。

之前 gem5 profile 已经说明 automorph 只占真实 EvalRotate 的很小部分。Ara 的这个 composite 也支持同样的叙事：更应该关注 keyswitch 里的 layout、FastKS、ModDown。

## 5. 放到 RVV 硬件架构里看

`fhe_evalrotate_like` 对 Ara2 的压力是混合型的。

第一段 `automorph_precomp`：

- indexed load；
- sequential store；
- 地址生成和 gather-like memory pattern。

第二段 `copy_layout`：

- unit-stride load/store；
- bulk data movement；
- 几乎没有 arithmetic。

第三段 `fastks_inner`：

- unit-stride 多数组 load；
- vector multiply-accumulate；
- accumulator load/store；
- 但当前没有 modular reduction。

第四段 `moddown_step`：

- vector load/store；
- modular subtraction；
- vector-scalar Barrett；
- mask correction。

因此它不是单一 bound。更准确的分类是：

> permutation/gather + memory/layout + arithmetic accumulation + modular reduction 的 composite。

这也是为什么整体加速比不如 leaf kernel。单独优化某一类指令，只能改善其中一段；完整 EvalRotate-like 仍然会被剩下的 dataflow 和 memory movement 拉住。

## 6. 对硬件扩展的启发

这个测试对后续硬件扩展的启发很直接：

> EvalRotate 的扩展方向不能只围绕一个 leaf kernel，要围绕 keyswitch 数据流。

从当前已经分析过的结果看：

- `auto_precomp` 有 indexed load，但真实 profile 里 automorph 不是大头；
- `copy_layout` 证明 data movement 不可忽略；
- `fastks_inner` 证明 fused accumulation 的 raw-array 形式硬件友好；
- `poly_mac_direct` 证明真正的 modular MAC 才是 FastKSCoreExt 更接近真实的 arithmetic 核心；
- `moddown_step` 证明 ApproxModDown 的复合链条会显著稀释单独 Barrett 的收益；
- `evalrotate_like` 则把这些现象放到一个组合测试里，显示整体加速比会回落到约 1.8x。

所以后续如果讲 RVV-based extension，最自然的路线不是：

```text
FHE 有 rotation -> 做 permutation unit
```

而是：

```text
MatVec 需要 EvalRotate
EvalRotate 主要受 keyswitch 限制
keyswitch 里有 modular MAC、ModDown、layout movement
这些都已经在 Ara2 baseline 中显示为真实成本
因此扩展应面向 RVV lane 内的 modular arithmetic/dataflow fusion
```

这条逻辑比单独强调 shuffle 更稳。

## 7. 当前结论

`fhe_evalrotate_like` 是当前 Ara2 上最重要的 composite baseline 之一。

结论如下：

- Ara 上 RVV 相对 scalar 约 1.81x；按 hw counter 约 1.99x；
- 它不是完整 OpenFHE EvalRotate，但结构上覆盖了 automorph、copy/layout、FastKS-like、ModDown-like；
- 组合后加速比明显低于多个 leaf kernel，说明 EvalRotate 的瓶颈是混合 dataflow，而不是单点 arithmetic；
- 它和 gem5 profile 的方向一致：真正重要的是 keyswitch 内部，而不是 automorph 本身；
- 后续硬件扩展应优先围绕 modular MAC、ModDown、layout/dataflow fusion，而不是只围绕 permutation。

在当前分析序列里，`fhe_evalrotate_like` 的定位是：

> CKKS MatVec / EvalRotate 主线的 Ara2 synthetic anchor，用来把 leaf kernel 结果连接回真实 workload 叙事。
