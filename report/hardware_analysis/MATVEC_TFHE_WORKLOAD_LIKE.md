# Ara2 Benchmark 分析：MatVec-like 与 TFHE-bootstrap-like workload

日期：2026-07-10

本文记录本轮补跑的两个 workload-like synthetic benchmark：

```text
fhe_matvec_like
fhe_tfhe_bootstrap_like
```

同时记录一个仍未形成有效性能结果的对象：

```text
fhe_switch_crt_basis_direct
```

这三个任务的日志目录是：

```text
hardware_baseline/logs/ara_missing_20260710_153847
```

## 1. 本轮结果总表

| app | 参数 | scalar-sw-cycles | sw-cycles | hw-cycles | 状态 |
|---|---:|---:|---:|---:|---|
| `fhe_matvec_like` | `N=1024, baby=2, giant=2, reps=1` | 725391 | 163160 | 152784 | PASS |
| `fhe_tfhe_bootstrap_like` | `N=256, nttRounds=2, mulRounds=2, reps=1` | 177350 | 48941 | 42370 | PASS |
| `fhe_switch_crt_basis_direct` | `N=128, sizeQ=3, sizeP=2, reps=1` | 182068 | 无 | 无 | FAILED / no vector result |

按 `sw-cycles` 计算：

| app | RVV speedup |
|---|---:|
| `fhe_matvec_like` | 4.45x |
| `fhe_tfhe_bootstrap_like` | 3.62x |

按 Ara testbench `hw-cycles` 计算：

| app | RVV speedup |
|---|---:|
| `fhe_matvec_like` | 4.75x |
| `fhe_tfhe_bootstrap_like` | 4.18x |

这两个 workload-like 测试都已经正确性通过。

## 2. MatVec-like 测了什么

入口：

```text
external_repos/ara/apps/fhe_matvec_like/main.c
```

当前轻量参数：

```text
N = 1024
baby = 2
giant = 2
reps = 1
```

它模拟的是 CKKS BSGS MatVec 的简化结构：

```text
for giant:
  inner = 0
  for baby:
    baby rotation-like automorph
    inner += diag * rotated_ct mod q
  giant rotation-like automorph
  result += rotated_inner mod q
```

也就是说，它组合了：

- `automorph_precomp_rvv`
- `poly_mac_rvv`
- `modadd_rvv_u64`

所以它比单独 `evalmult_pt_like` 更接近 MatVec 的结构，因为它包含 baby/giant rotation-like 组织；但它仍然不是完整 OpenFHE MatVec：

- 没有真实 CryptoContext；
- 没有真实 ciphertext/plaintext object；
- 没有完整 DCRT 多 tower；
- rotation-like 部分只是 automorph，不含完整 EvalRotate keyswitch；
- 参数规模比真实 `MatVec-64` 小很多。

## 3. MatVec-like 结果怎么理解

结果：

```text
scalar-sw-cycles: 725391
sw-cycles:        163160
hw-cycles:        152784
```

这个结果说明：

> 在 Ara2 上，把 automorph + modular MAC + modadd 组合成一个 MatVec-like workload 后，RVV 仍然有明显收益。

按 `sw-cycles` 是 4.45x，按 `hw-cycles` 是 4.75x。这个加速比高于 `evalrotate_like`，原因并不奇怪：

- 当前 `matvec_like` 的 rotation-like 部分只做 automorph，没有完整 keyswitch；
- 主要重计算落在 `poly_mac_rvv`；
- 而 `poly_mac_rvv` 在 Ara 上本来就是比较适合 RVV 的路径。

所以这个结果不能用来说明完整 CKKS MatVec 已经在 Ara 上有 4x 以上收益。它更准确的意义是：

> 如果 MatVec 中的 compute-heavy 部分被整理成规则 automorph + modular MAC + add，Ara RVV 可以很好覆盖；真正会拉低完整 MatVec 的，仍然是 EvalRotate / keyswitch。

这和之前的总判断一致。

## 4. TFHE-bootstrap-like 测了什么

入口：

```text
external_repos/ara/apps/fhe_tfhe_bootstrap_like/main.c
```

当前轻量参数：

```text
N = 256
nttRounds = 2
mulRounds = 2
reps = 1
```

它模拟的是 TFHE bootstrap 热路径中的三个低层组成：

```text
NTT butterfly-like
poly modular MAC
signed decomposition
```

代码结构是：

```text
for nttRounds:
  ntt_bfly

for mulRounds:
  poly_mac

signed_decomp
```

它不是完整 TFHE gate bootstrap：

- 没有完整 blind rotation 控制流；
- 没有真实 CMUX 序列；
- 没有完整 external product；
- 没有真实 OpenFHE BinFHE object；
- 参数规模是 smoke 级别。

## 5. TFHE-bootstrap-like 结果怎么理解

结果：

```text
scalar-sw-cycles: 177350
sw-cycles:         48941
hw-cycles:         42370
```

按 `sw-cycles` 是 3.62x，按 `hw-cycles` 是 4.18x。

这个结果有两个含义。

第一，TFHE-like 的规则 arithmetic 组合在 Ara 上仍然能被 RVV 加速。这里的收益主要来自：

- NTT-like arithmetic；
- modular MAC；
- 一部分 signed decomposition。

第二，它不能掩盖 `signed_decomp_direct` 的问题。之前单独分析 `signed_decomp_direct` 时，Ara 上 RVV 只有约 1.47x，明显低于 gem5 / 软件报告里的 9.11x。现在 TFHE-like 整体仍然有 3.62x，是因为里面还有 NTT-like 和 modular MAC 这些更适合 RVV 的部分。

所以当前 TFHE 方向的结论应该写成：

> Ara 上 TFHE-like arithmetic composite 可以跑出可观 RVV 收益，但 SignedDecomp 的 Ara/gem5 差异仍然没有解决，不能直接把软件侧 9.11x SignedDecomp 作为硬件结论。

## 6. SwitchCRTBasis 当前状态

本轮也重新尝试了：

```text
fhe_switch_crt_basis_direct
```

为了避免太重，参数缩小为：

```text
N = 128
sizeQ = 3
sizeP = 2
reps = 1
```

日志显示 scalar 阶段完成：

```text
[scalar-sw-cycles]: 182068
```

但随后 Ara testbench 失败：

```text
Core Test *** FAILED *** (tohost = 8)
```

因此没有得到：

```text
[sw-cycles]
[hw-cycles]
SUCCESS
```

这说明 `fhe_switch_crt_basis_direct` 当前不能作为有效性能结果使用。后续如果要研究 CRT basis switch，需要先 debug 这个 direct-port 测试的正确性或运行路径，而不是把它写进成功 baseline。

## 7. 对总判断的影响

这次新结果对当前硬件方向判断有三个影响。

第一，MatVec-like workload 层终于有了 Ara 成功结果。虽然它是轻量 synthetic，但至少证明：

```text
automorph + modular MAC + modadd
```

这种组合在 Ara RVV 上能跑通，并且收益明显。

第二，TFHE-bootstrap-like 也有了成功结果。它说明 TFHE 方向不是不能跑，但需要谨慎解释 SignedDecomp。

第三，SwitchCRT 仍然是缺口。这一点反而强化了当前排序：

- 现在可以有把握讨论 modular MAC；
- 可以继续讨论 ModDown；
- 但 CRT basis switch 还不能拿 Ara 数字说话。

## 8. 当前结论

本轮补跑后，workload-like 层比之前完整了：

- CKKS MatVec-like：已跑通；
- TFHE bootstrap-like：已跑通；
- SwitchCRTBasis direct-port：仍未跑通。

对后续 RVV-based hardware extension 的影响是：

```text
最强候选仍然是 fused modular MAC 和 ApproxModDown chain。
```

MatVec-like 和 TFHE-like 的成功结果说明，规则 modular arithmetic composite 在 Ara 上可以稳定受益；但完整 CKKS MatVec / EvalRotate 的关键限制仍然是 keyswitch，尤其是：

- FastKSCoreExt modular MAC；
- ApproxModDown；
- layout/dataflow；
- CRT basis switch 这个尚未跑通的缺口。

因此，这次结果没有改变总方向，而是把 workload-like 层的证据补上了。
