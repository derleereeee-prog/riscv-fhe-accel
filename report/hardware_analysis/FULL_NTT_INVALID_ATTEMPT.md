# Ara2 NTT 尝试记录：非同算法 baseline，不能用于结论

日期：2026-07-11

这份文件只保留一次错误尝试的记录。它不是有效 benchmark 分析，也不应该用于后续硬件扩展结论。

## 1. 结论先写清楚

`external_repos/ara/apps/fhe_ntt_full` 当前实现和 gem5 / 软件主线中的 NTT 实现不是同一个算法。

因此：

```text
当前 fhe_ntt_full 结果不能作为 Ara2 NTT baseline
当前 fhe_ntt_full 结果不能和 gem5 NTT 结果对照
当前 fhe_ntt_full 结果不能支撑任何 NTT 硬件扩展判断
```

它只能说明：一个标准 DIT/GS 风格的 full NTT smoke 在 Ara 上可以跑通。但这不是我们需要的东西。

## 2. 为什么无效

gem5 / 软件主线实际使用的是：

```text
ntt_korn_lambiote_vector
intt_pease_vector_mulh
```

对应文件：

```text
ntt/ntt-rvv.cpp
```

这套实现的特点是：

- Korn-Lambiote / Pease layout；
- 不是标准自然序 DIT/GS；
- 使用 auxiliary buffer；
- early stages 通过特殊 layout 保持 `vl=8`；
- 使用 `vrgather`、`vsse64` 等特殊调度；
- twiddle/precon table 来自 OpenFHE；
- 是之前 gem5 软件加速结果真正注入的实现。

而当前 Ara `fhe_ntt_full` 是：

- 标准 Cooley-Tukey DIT forward；
- 标准 GS DIF inverse；
- 自己生成 50-bit NTT prime 和 twiddle table；
- 沿 `j` 维度做 unit-stride RVV；
- 使用 unsigned Shoup；
- 只在 `N=64` 下做 roundtrip smoke。

二者只是在数学上都叫 NTT，不是同一个算法，也不是同一个数据布局。

## 3. 已跑结果只能作为废弃记录

已跑日志：

```text
hardware_baseline/logs/ara_ntt_full_n64_unsigned_20260711/run_fhe_ntt_full.log
```

结果：

| 项目 | cycles |
|---|---:|
| scalar-sw-cycles | 81705 |
| sw-cycles | 22448 |
| hw-cycles | 21821 |

这个结果虽然 `SUCCESS`，但不能用于研究结论。原因不是正确性失败，而是研究对象不对。

## 4. 正确解决方案

如果要做 Ara2 上的 NTT baseline，必须移植和 gem5/software 一致的实现：

```text
ntt_korn_lambiote_vector
intt_pease_vector_mulh
```

需要做的不是再跑当前 `fhe_ntt_full`，而是：

1. 把 `ntt/ntt-rvv.cpp` 里的 KL/Pease 实现迁到 Ara bare-metal；
2. 去掉 `malloc/free/log2` 这类不适合 Ara app 的依赖；
3. 用静态 auxiliary buffer；
4. 用 Ara app 内的固定参数和 twiddle/precon table；
5. 保证 forward/inverse 与软件侧同算法；
6. 再跑 Ara2 cycle。

在这之前，NTT 方向在 Ara2 上没有有效 baseline。

