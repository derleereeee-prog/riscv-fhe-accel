# Ara2 NTT KL/Pease 同算法 baseline：第一步 smoke

日期：2026-07-11

这份报告记录一个新的、有效方向的 NTT Ara2 baseline：

```text
external_repos/ara/apps/fhe_ntt_kl_pease
```

它和前一个 `fhe_ntt_full` 不同。`fhe_ntt_full` 是标准 DIT/GS，不是 gem5/software 的算法，所以已经被标为无效尝试。这里新做的是把软件侧真正使用的 Korn-Lambiote / Pease 结构搬到 Ara bare-metal。

## 1. 当前做了什么

当前 Ara app 包含：

```text
external_repos/ara/apps/fhe_ntt_kl_pease/main.c
external_repos/ara/apps/fhe_ntt_kl_pease/kernel/ntt_kl_pease.c
external_repos/ara/apps/fhe_ntt_kl_pease/kernel/ntt_kl_pease.h
```

已移植：

```text
ntt_korn_lambiote_vector_static
intt_pease_vector_static
```

来源对应软件侧：

```text
ntt/ntt-rvv.cpp
ntt_korn_lambiote_vector
intt_pease_vector_mulh
```

关键点：

- 没有继续使用标准 DIT/GS full NTT；
- forward 保留 KL 的 stage A/B/C 结构；
- inverse 保留 Pease 的 stage A/B/C/D 结构；
- 保留 `vsse64` / `vlse64` / `vrgather` 等关键 RVV 访存和调度形态；
- 去掉 `malloc/free/log2`，改成 Ara app 内静态 buffer；
- 当前用 scalar reference 分别验证 forward 和 inverse 输出。

## 2. scalar 口径

当前 scalar 不是像 gem5 那样通过“编译时禁用 V 扩展”得到的完整 scalar binary。

当前口径是：

```text
同一个 Ara app 内：
  scalar reference = 手写 scalar KL/GS reference
  RVV path         = KL/Pease RVV 移植版本
```

这么做的原因是 Ara app 当前把 scalar 和 RVV 放在同一个 bare-metal binary 里。若要完全复刻 gem5 的 no-V scalar 口径，需要额外拆成两个 binary：

```text
scalar binary: 编译为 rv64gc，不链接任何 RVV intrinsic
rvv binary   : 编译为 rv64gcv，链接 KL/Pease RVV kernel
```

这可以做，但不是当前这次结果的口径。所以下面的 speedup 应理解为：

```text
Ara 上手写 scalar reference vs Ara 上 KL/Pease RVV kernel
```

不是：

```text
Ara no-V full scalar binary vs Ara RVV binary
```

这一点后续写论文或组会时必须说清楚。

## 3. 当前参数

```text
N = 64
q = 10023405405
config = 2_lanes_512
reps = 1
```

这里先用 small-q smoke，不是最终 FHE 参数。原因是 KL/Pease 原代码使用 signed `vmulh` Shoup 路径；为了先验证算法移植和 Ara 路径，当前先采用 `ntt/test.cpp` 同风格的小模数。

这不是最终性能数据，只是确认“同算法 Ara 路径已经存在并能跑通”。

## 4. Ara2 结果：N=64 smoke

日志：

```text
hardware_baseline/logs/ara_ntt_kl_pease_fwd_inv_20260711/run_fhe_ntt_kl_pease.log
```

结果：

| 测试 | scalar cycles | RVV sw cycles |
|---|---:|---:|
| forward KL | 11510 | 5275 |
| inverse Pease | 9181 | 5542 |

硬件计数窗口覆盖 forward + inverse 两段 RVV：

| 项目 | cycles |
|---|---:|
| hw-cycles | 9775 |

结果：

```text
SUCCESS.
```

也就是说，当前 forward KL 和 inverse Pease 的 Ara RVV 输出都已经和 scalar reference 对齐。

## 5. Ara2 结果：N=256 smoke

日志：

```text
hardware_baseline/logs/ara_ntt_kl_pease_n256_20260711/run_fhe_ntt_kl_pease.log
```

参数：

```text
N = 256
q = 10023405405
reps = 1
config = 2_lanes_512
```

结果：

| 测试 | scalar cycles | RVV sw cycles | speedup |
|---|---:|---:|---:|
| forward KL | 56559 | 24222 | 2.33x |
| inverse Pease | 53270 | 25721 | 2.07x |

硬件计数窗口覆盖 forward + inverse 两段 RVV：

| 项目 | cycles |
|---|---:|
| hw-cycles | 45797 |

结果：

```text
SUCCESS.
```

这个结果比 N=64 更像一个可用 smoke，因为它已经覆盖更多 stage，并且运行时间仍然可控。forward 和 inverse 都通过了 scalar reference 对齐。

## 6. 和 N=64 的对照

| N | forward scalar | forward RVV | forward speedup | inverse scalar | inverse RVV | inverse speedup |
|---:|---:|---:|---:|---:|---:|---:|
| 64 | 11510 | 5275 | 2.18x | 9181 | 5542 | 1.66x |
| 256 | 56559 | 24222 | 2.33x | 53270 | 25721 | 2.07x |

可以看到，N 从 64 到 256 后：

- forward KL 的加速比略微上升；
- inverse Pease 的加速比明显上升；
- 这符合直觉：N 更大时 KL/Pease 里全宽 RVV stage 的比例更高，固定控制/启动成本被摊薄。

但这个趋势还不能外推到 N=1024/4096，因为：

- 当前 still small-q；
- Verilator 成本会快速增加；
- 真正 OpenFHE twiddle/precon table 还没接入；
- Ara 的 memory/strided load-store 行为可能在更大 N 上改变瓶颈。

## 7. 这个结果能说明什么

它能说明：

```text
Ara2 上已经有了 gem5/software 同算法 NTT 路径的第一版 smoke。
```

这比 `ntt_bfly` 和 `fhe_ntt_full` 都更接近我们真正需要的 baseline：

- `ntt_bfly` 太局部，只是 butterfly arithmetic；
- `fhe_ntt_full` 是 full transform，但算法不对；
- `fhe_ntt_kl_pease` 才是软件侧 KL/Pease 算法的 Ara 移植方向。

## 8. 这个结果不能说明什么

它还不能直接作为最终硬件 baseline。原因：

- 当前只有 `N=64/256`；
- 当前是 small-q，不是 OpenFHE 实际 CKKS/TFHE 参数；
- 当前 forward 和 inverse 是分别和 scalar reference 对齐，还不是完整 OpenFHE `SetFormat` 路径；
- 当前没有跑 `N=1024/4096`；
- 当前还没有用 OpenFHE 捕获的真实 twiddle/precon table；
- 当前 cycle 不能和 gem5 的 NTT(1024/4096) 直接比较。

所以它是“同算法移植 smoke 成功”，不是最终结论。

## 9. 下一步

下一步应该沿这个 app 继续，而不是回到 `fhe_ntt_full`：

1. 把 `N` 提到 1024，观察 Verilator 时间和 correctness；
2. 研究 50-bit/OpenFHE modulus 下 signed Shoup precon 的兼容性；
3. 尽量导入或复刻 OpenFHE 真实 twiddle/precon table；
4. 最后再和 gem5 NTT(1024/4096) 做结构对照。

在这些完成之前，NTT 仍然不应该作为硬件扩展第一候选；它只是重新有了一个正确的 Ara baseline 入口。

## 10. 和 gem5/Ara speedup gap 调查的关系

这份 NTT 报告只证明：

```text
Ara 上的 KL/Pease 同算法路径已经能跑通。
```

它不单独解释为什么 gem5 和 Ara 的 speedup 差距很大。这个问题现在单独记录在：

```text
report/hardware_analysis/GEM5_ARA_SPEEDUP_GAP_INVESTIGATION.md
```

当前初步结论是：

- Barrett 算术核已经能证明存在平台级 / 微架构模型级 gap；
- Automorph sensitivity 已经证明 gem5 默认 `simd_ldst=8` 会显著放大置换/访存型 kernel 的 speedup；
- NTT KL/Pease 的 `vsse64` / `vlse64` / `vrgather` 形态更接近第二类问题，所以后续需要补 gem5 NTT sensitivity 和 Ara N=512/1024。
