# Ara2 Benchmark 分析 10：Poly MAC Direct

日期：2026-07-10

本文分析第十个测试：

```text
fhe_poly_mac_direct
```

这个测试比前一个 `fhe_fastks_inner` 更重要。`fastks_inner` 只用了普通整数 `vmacc`，而 `poly_mac_direct` 测的是更接近 CKKS keyswitch / FastKSCoreExt 的真实结构：

```text
acc[i] = acc[i] + a[i] * b[i] mod q
```

也就是 fused polynomial modular multiply-accumulate。

它的意义是回答：

> 如果我们把 OpenFHE 里 `cTilda += digit * key` 这种对象表达式，改成 raw-array fused modular MAC，在 Ara2 上会是什么性质？

## 1. 这个测试测了什么

Ara 入口：

```text
external_repos/ara/apps/fhe_poly_mac_direct/main.c
external_repos/ara/apps/fhe_poly_mac_direct/kernel/poly_mac_direct.c
pmul/poly_mac_rvv.c
```

当前有效结果来自 smoke 配置：

```text
N = 256
diags = 16
reps = 1
q = 1125899906842597
VLEN = 512
config = 2_lanes_512
```

每个 diagonal / key polynomial 上执行：

```text
for i in N:
  prod = diag[d][i] * ct[i] mod q
  acc[i] = acc[i] + prod mod q
```

总 modular MAC 数量是：

```text
N * diags * reps = 256 * 16 * 1 = 4096
```

RVV kernel `poly_mac_rvv` 的核心是：

```text
vle64(acc)
vle64(a)
vle64(b)
Barrett multiply:
  vmulhu(a,b)
  vmul(a,b)
  shift/or
  vmulhu(x1,mu)
  vmul(x1,mu)
  shift/or
  vmul(q_est,q)
  vsub
  conditional subtract twice
vadd(acc, prod)
conditional subtract
vse64(acc)
```

所以它不是普通 MAC，而是：

```text
vector modular multiply + vector modular add + fused store
```

## 2. Ara RTL 结果

日志：

```text
hardware_baseline/logs/ara_small_smoke_20260709_235136/run_fhe_poly_mac_direct.log
```

结果：

| 项目 | cycles |
|---|---:|
| scalar-sw-cycles | 487063 |
| sw-cycles | 100247 |
| hw-cycles | 99053 |

Ara 上 RVV 相对 scalar 的加速约为：

```text
487063 / 100247 = 4.86x
```

按 modular MAC 折算：

| 项目 | cycles / modular MAC |
|---|---:|
| scalar | 118.91 |
| RVV | 24.48 |

和前一个 `fhe_fastks_inner` 对照：

| 测试 | 操作 | RVV cycles / MAC |
|---|---|---:|
| `fhe_fastks_inner` | 普通 integer MAC | 5.44 |
| `fhe_poly_mac_direct` | Barrett modular MAC | 24.48 |

这个对照非常关键：FastKSCoreExt 的真实困难不在“乘加”这个词本身，而在 `mod q`。一旦把 Barrett reduction 加进来，每个 MAC 的成本就显著上升。

## 3. 和 gem5 / 软件结果怎么对照

之前 gem5 / 软件 profile 已经说明，EvalRotate 的 keyswitch 内部有一个很大的 `FastKSCoreExt` 部分：

```text
FastKSCoreExt total        : 2,063,027 cycles, 29.3%
copy/loop overhead est.    : 1,376,136 cycles, 19.6%
```

软件分析里的关键发现是：OpenFHE 当前写法把内积写成对象表达式：

```cpp
cTilda0.SetElementAtIndex(i, cTilda0.GetElementAtIndex(i) + cji * bji);
```

这个表达式会导致：

- `cji * bji` 创建一个 32KB `PolyImpl` 临时对象；
- `cTilda + temp` 再创建一个 32KB `PolyImpl` 临时对象；
- 每次内层迭代伴随 malloc/free/memcpy；
- 真正的 Barrett 和 ModAdd 反而被对象层开销包住。

当时提出的优化路线是：

```text
把 cTilda += cji * key 改成 raw-array fused modular MAC
```

`pmul/poly_mac_rvv.c` 就是这个方向的核心内核。现在 Ara 的 `fhe_poly_mac_direct` 说明，这个内核在 RTL 上可以跑通，并且相对 scalar 有约 4.86x 的加速。

不过它和 gem5 里的完整 EvalRotate 仍然不能直接等同：

- Ara 当前只跑 `N=256, diags=16, reps=1`；
- gem5 EvalRotate 是完整 OpenFHE workload，包含 PrecomputeCore、FastKSCoreExt、ApproxModDown、NTT、SwitchCRT、copy/layout；
- Ara 这里没有 C++ 对象层，也没有完整 keyswitch 调度；
- Ara 这里的 q/Barrett 参数固定，且只测一个 direct-port kernel。

所以这个测试的正确用法是：

> 它证明 fused modular MAC 是一个可落到 Ara RVV 硬件上的有效 kernel，但还不能单独证明完整 EvalRotate 的最终收益。

## 4. 它在 CKKS / FHE 结构里的位置

CKKS EvalRotate 的重心在 keyswitch。keyswitch 中 `FastKSCoreExt` 的核心数学结构就是：

```text
for digit:
  for tower:
    cTilda0[t] += digit[t] * evk_b[d][t] mod q
    cTilda1[t] += digit[t] * evk_a[d][t] mod q
```

这和 `poly_mac_direct` 的结构高度一致：

```text
acc += diag * ct mod q
```

因此在已经分析过的测试里，`fhe_poly_mac_direct` 比 `fhe_barrett` 更接近 FastKSCoreExt：

- `fhe_barrett` 只测 `a*b mod q`；
- `fhe_modadd_direct` 只测 `acc+prod mod q`；
- `fhe_fastks_inner` 只测普通 integer MAC；
- `fhe_poly_mac_direct` 把 `Barrett multiply + modular add + acc store` 放到一个 kernel 里。

这也是它对后续硬件扩展最有价值的地方。

## 5. 放到 RVV 硬件架构里看

从 Ara2 角度看，`fhe_poly_mac_direct` 同时压多个资源。

每个 vector chunk 需要：

- 读 `acc`；
- 读 `a`；
- 读 `b`；
- 做多次 `vmul/vmulhu`；
- 做 shift/or 估商；
- 做 conditional subtract；
- 做 modular add；
- 写回 `acc`。

所以它既不是单纯 memory-bound，也不是单纯 multiply-bound。更准确的分类是：

> vector modular arithmetic chain + accumulator memory traffic 混合受限。

和 `fhe_moddown_step` 相比：

- 两者都包含 Barrett；
- `moddown_step` 是 `diff * const mod q`，偏 vector-scalar；
- `poly_mac_direct` 是 `a * b mod q`，偏 vector-vector；
- `poly_mac_direct` 还多了 accumulator load/add/store。

和 `fhe_fastks_inner` 相比：

- `fastks_inner` 使用 `vmacc`，硬件路径短；
- `poly_mac_direct` 需要完整 Barrett reduction，路径长很多；
- 因此 `poly_mac_direct` 更接近真实 FHE modular arithmetic 压力。

## 6. 对硬件扩展的启发

`fhe_poly_mac_direct` 是目前最自然的 RVV-based extension 候选之一。

原因不是因为它单独加速比最高，而是因为它满足几条研究叙事上的要求：

1. 它对应真实 workload 里的大头：EvalRotate / keyswitch / FastKSCoreExt；
2. 它不是孤立 arithmetic，而是 FHE 中反复出现的 `acc += a*b mod q`；
3. 它能解释为什么只看 Barrett 不够：真实路径还需要 accumulator 读写和 modular add；
4. 它能解释为什么只看 copy/layout 也不够：FastKSCoreExt 既有对象层搬运，也有 modular MAC 计算；
5. 它和“少量 RVV-based 硬件扩展”叙事天然一致：不是外挂一个巨大 FHE ASIC，而是增强 RVV lane 里的 modular MAC 数据通路。

如果后续要设想 ISA / microarchitecture extension，`poly_mac_direct` 指向的不是普通 `vmacc`，而是类似：

```text
vacc = vacc + (va * vb mod q) mod q
```

或者更现实地说：

- 减少 Barrett reduction 的指令条数；
- 减少 `prod` 中间值在 vector register 里的往返；
- 把 multiply-high、估商、conditional subtract 串成更短的 lane datapath；
- 对 accumulator load/add/store 做更好的融合。

这类方向比“优化 ModAdd”或“优化普通 MAC”更能支撑 FHE-specific RVV extension。

## 7. 当前结论

`fhe_poly_mac_direct` 是当前 Ara2 小任务里最有硬件扩展价值的测试之一。

结论如下：

- Ara 上 RVV 相对 scalar 约 4.86x；
- 当前规模是 smoke：`N=256, diags=16, reps=1`，还不能直接代表完整 EvalRotate；
- 每个 modular MAC 的 RVV 成本约 24.48 cycles，明显高于普通 `vmacc` 的约 5.44 cycles；
- 它说明 FastKSCoreExt 的关键问题不是普通乘加，而是 modular MAC 的 Barrett reduction 链和 accumulator 数据流；
- 它比单独 Barrett / ModAdd / fastks_inner 更接近真实 CKKS keyswitch 内积；
- 后续 RVV-based extension 可以优先围绕 fused modular MAC 继续展开。

在当前分析序列里，`fhe_poly_mac_direct` 的定位是：

> CKKS EvalRotate / FastKSCoreExt 路径上，最接近 ISA 扩展动机的 arithmetic-dataflow kernel。
