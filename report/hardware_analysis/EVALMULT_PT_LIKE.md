# Ara2 Benchmark 分析 11：EvalMult(ct,pt)-like Composite

日期：2026-07-10

本文分析第十一个测试：

```text
fhe_evalmult_pt_like
```

这个测试对应 CKKS `EvalMult(ct, pt)` 的 synthetic composite。它不是完整 OpenFHE EvalMult，也不是完整 NTT/INTT 流程；它把两个已经分析过的低层结构组合起来：

```text
NTT butterfly-like step + polynomial modular MAC
```

它的作用是观察：

> 当 NTT-like arithmetic 和 pointwise modular multiply-accumulate 连在一起时，Ara2 上 RVV 的收益是否还能保持。

## 1. 这个测试测了什么

Ara 入口：

```text
external_repos/ara/apps/fhe_evalmult_pt_like/main.c
external_repos/ara/apps/fhe_evalmult_pt_like/kernel/evalmult_pt_like.c
```

当前有效结果来自 smoke 配置：

```text
N = 256
stages = 6
reps = 1
q = 1125899906842597
VLEN = 512
config = 2_lanes_512
```

每个 stage 做两步：

```text
ntt_bfly(ct, pt, w, wp) -> tmp0, tmp1
poly_mac(acc, tmp0, tmp1)
```

也就是：

```text
for s in stages:
  tmp0,tmp1 = NTT butterfly-like transform(ct, pt)
  acc += tmp0 * tmp1 mod q
```

其中：

- `ntt_bfly_rvv_u64` 来自 `fhe_ntt_bfly`；
- `poly_mac_rvv` 来自 `pmul/poly_mac_rvv.c`；
- `poly_mac_rvv` 内部包含 Barrett modular multiply 和 modular add。

所以这个测试组合了两类压力：

- NTT butterfly-like 的加减、乘 twiddle、模约简；
- pointwise modular MAC 的 Barrett reduction 和 accumulator 写回。

## 2. Ara RTL 结果

日志：

```text
hardware_baseline/logs/ara_small_smoke_20260709_235136/run_fhe_evalmult_pt_like.log
```

结果：

| 项目 | cycles |
|---|---:|
| scalar-sw-cycles | 434098 |
| sw-cycles | 69683 |
| hw-cycles | 68511 |

Ara 上 RVV 相对 scalar 的加速约为：

```text
434098 / 69683 = 6.23x
```

总 stage-coefficient 数量为：

```text
N * stages * reps = 256 * 6 * 1 = 1536
```

按每个 stage-coefficient 折算：

| 项目 | cycles / stage-coefficient |
|---|---:|
| scalar | 282.62 |
| RVV | 45.37 |

这个数不能和单独 `poly_mac_direct` 的 cycles/MAC 直接等同，因为每个 stage 还包含一次 `ntt_bfly`。但它能说明：把 butterfly-like 和 modular MAC 放在一起之后，RVV 仍然有比较明显的收益。

## 3. 和 gem5 / 软件结果怎么对照

之前 gem5 / 软件结果里，`EvalMult(ct,pt)` 是 CKKS MatVec 的重要组成部分。

软件报告中，修正后的端到端结果是：

```text
EvalMult(ct,pt): scalar 5,669,669 cycles
EvalMult(ct,pt): RVV    1,934,585 cycles
speedup: 2.93x
```

早期报告也反复强调：

```text
EvalMult(ct,pt) 不含 keyswitch，
主要热路径是 NTT + Barrett pointwise multiply + inverse-side flow。
```

Ara 的 `fhe_evalmult_pt_like` 和这个结论方向一致：它把 NTT-like 和 modular multiplication 放在一起，作为 EvalMult 的硬件侧 synthetic proxy。

但这里必须注意差异：

- gem5 跑的是 OpenFHE 里的真实 EvalMult(ct,pt)；
- Ara 跑的是简化组合，不含完整 NTT/INTT stage schedule；
- Ara 当前只有 `N=256, stages=6, reps=1`，是 smoke 规模；
- Ara 没有 OpenFHE 对象层和完整 ciphertext/plaintext 数据结构；
- Ara 这里没有真实 CKKS rescale 或完整 DCRT 多 tower。

所以它不能直接用来替代 gem5 的 EvalMult 数字。它的正确用法是：

> 作为 Ara2 上 EvalMult-like arithmetic composition 的 baseline，验证 NTT-like + modular MAC 组合在 RVV 上是硬件友好的。

## 4. 它在 CKKS / MatVec 结构里的位置

CKKS MatVec 的 BSGS 结构里，`EvalMult(ct,pt)` 是非常重要的部分。

之前软件主线里，MatVec 大致由：

```text
baby/giant EvalRotate
EvalMult(ct, pt)
EvalAdd
```

组成。EvalRotate 里有 keyswitch，复杂且 dataflow 很重；而 EvalMult(ct,pt) 相对干净，主要由 NTT 和 pointwise modular multiply 构成。

这也是为什么软件报告里 EvalMult 的加速比通常比 EvalRotate 更好：

- EvalMult 没有 keyswitch；
- 没有 large DCRTPoly copy/layout 黑箱；
- 主要热点更容易落在 RVV 已经优化过的 NTT / Barrett / ModMul 上。

Ara 的 `fhe_evalmult_pt_like` 正是为了给这条路径建立一个硬件侧对应物。它不是最终 workload，但它帮助我们确认：

> 对于不含 keyswitch 的 compute-heavy FHE 路径，RVV baseline 本身已经比较自然。

## 5. 放到 RVV 硬件架构里看

从 Ara2 角度看，这个测试压到两类硬件资源。

第一类是 NTT butterfly-like 部分：

- unit-stride load；
- modular add/sub；
- twiddle multiply；
- modular reduction；
- store tmp0/tmp1。

第二类是 poly MAC 部分：

- load acc/tmp0/tmp1；
- Barrett multiply；
- modular add；
- store acc。

因此它主要压力在：

- vector load/store bandwidth；
- lane integer multiplier；
- `vmulhu/vmul` reduction 链；
- vector add/sub/compare；
- vector register file。

它没有 automorphism 的 indexed gather，也没有 keyswitch object copy/layout，也没有 FastKSCoreExt 的完整多 digit 多 tower调度。

所以它可以归类为：

> compute-heavy modular arithmetic composite，核心压力在 vector modular multiply/reduction，同时伴随规则 unit-stride memory。

这类 workload 是 RVV 比较擅长的，因为数据访问规则、元素独立、没有复杂控制流。

## 6. 对硬件扩展的启发

`fhe_evalmult_pt_like` 的启发和 `fhe_poly_mac_direct` 有区别。

`poly_mac_direct` 更像 ISA extension 的直接候选：

```text
acc += a*b mod q
```

而 `evalmult_pt_like` 更像一个复合验证：

```text
如果底层 NTT-like 和 modular MAC 都被 RVV 覆盖，
组合起来是否仍然保持收益？
```

当前结果显示是的：Ara 上 RVV 在这个组合中仍有约 6.23x 的 scalar speedup。

但这也说明另一件事：

> EvalMult(ct,pt) 本身可能不是最需要新 ISA 扩展的地方，因为现有 RVV 已经能比较自然地覆盖它的规则 compute-heavy 部分。

如果后续扩展 modular MAC，它会让 EvalMult 继续受益；但从“创新点”和“瓶颈解释”看，EvalRotate / keyswitch 的 dataflow 和 modular MAC 组合更有说服力。

因此，EvalMult-like 在研究叙事里的角色应该是：

- 支撑 MatVec 中 compute-heavy 路径的 RVV baseline；
- 说明 RVV 对规则 FHE arithmetic 已经有效；
- 为 modular MAC extension 提供额外受益场景；
- 但不是单独定义硬件扩展的最强理由。

## 7. 当前结论

`fhe_evalmult_pt_like` 是一个有用的复合算子 baseline。

结论如下：

- Ara 上 RVV 相对 scalar 约 6.23x；
- 它组合了 NTT butterfly-like step 和 Barrett modular MAC；
- 当前规模是 smoke：`N=256, stages=6, reps=1`，不能直接等同 OpenFHE EvalMult；
- 结果方向和 gem5 软件结论一致：EvalMult(ct,pt) 是规则 compute-heavy 路径，RVV 覆盖效果较好；
- 它支持 modular arithmetic / modular MAC 是重要硬件路径，但单独作为 ISA 扩展动机不如 EvalRotate / keyswitch 强。

在当前分析序列里，`fhe_evalmult_pt_like` 的定位是：

> CKKS MatVec 中 EvalMult 路径的 Ara2 synthetic baseline，用来证明规则 modular arithmetic composite 在 RVV 上是可行且高收益的。
