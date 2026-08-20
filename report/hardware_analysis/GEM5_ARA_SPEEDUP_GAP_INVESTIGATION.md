# gem5 与 Ara speedup gap 初步调查

日期：2026-07-11

这份记录回答当前对话的核心问题：

```text
为什么 gem5 上看到的 RVV speedup 往往明显大于 Ara RTL 上的 speedup？
我们已经做了哪些测试来支持这个解释？
下一步还应该补哪些测试？
```

## 1. 当前判断

当前最稳的解释不是单一原因，而是三层叠加：

1. **gem5 baseline 是高性能 O3 + 抽象 RVV FU，不是 Ara RTL 的精确模型。**
   - `gem5-model/main.py` 使用 `RiscvO3CPU`、`issueWidth=12`、`ROB=630`、`LQ=630`、`VLEN=512`、128B cache line 和 L3。
   - `gem5-model/func_units.py` 中默认有 `CustomSIMD.count=2` 和 `CustomSIMDLdSt.count=8`。
   - vector load/store op class 包括 unit-stride、strided、indexed，FU 层都是抽象流水化资源。

2. **Ara 2-lane RTL 把真实向量协处理器成本暴露出来。**
   - 当前 Ara 配置是 `2_lanes_512`。
   - 即使同样是 VLEN=512，Ara 仍是 CVA6 + Ara dispatch / VLSU / lane / slide-gather / VRF 物理结构。
   - gem5 不显式建模 Ara 的 dispatcher、VLSU 内部、VRF banking、slide/gather 网络和跨 lane 成本。

3. **kernel 类型决定 gap 来源。**
   - Barrett 这类 unit-stride 算术核：gap 主要来自 gem5 抽象向量 compute/datapath 过理想，以及 Ara 真实 RTL 开销。
   - Automorph / NTT KL-Pease 这类置换/非连续访存核：除了上述原因，还会额外受到 strided/indexed/gather/store 的真实硬件成本影响。

因此，我们现在不应该说：

```text
Ara 结果推翻了 gem5 结果。
```

更准确的说法是：

```text
gem5 结果证明高性能 O3 RVV 抽象模型下软件 RVV 有价值；
Ara 结果证明在真实 2-lane RVV RTL 上，同一类 kernel 的有效吞吐会低很多，尤其是置换/访存型 kernel。
```

## 2. 已完成测试 A：Barrett 平台 gap

Barrett 是最干净的算术核对照，因为它不依赖 NTT 的复杂 stage layout。

### gem5 baseline

来源：

```text
results/pre_extension_baseline_2026_07/logs/barrett.log
```

`q~50bit, N=4096`：

| 平台 | scalar cycles | RVV cycles | RVV cycles/element | speedup |
|---|---:|---:|---:|---:|
| gem5 O3 RVV | 121447 | 18482 | 4.5 | 6.5x |

### Ara baseline

来源：

```text
hardware_baseline/logs/ara_20260709_101809/run_fhe_barrett_gem5_like.log
```

`q~50bit, N=4096`：

| 平台 | scalar cycles | RVV hw-cycles | RVV cycles/element | speedup |
|---|---:|---:|---:|---:|
| Ara 2-lane RTL | 588006 | 83459 | 20.4 | 7.0x |

### 结论

Barrett 的 Ara RVV 吞吐约为：

```text
83,459 / 18,482 = 4.52x gem5 RVV cycles
```

这个差距出现在最简单的 modmul kernel 上，所以它不能归咎于 NTT 算法没对齐。它证明至少存在一个平台级 / 微架构模型级 gap。

## 3. 已完成测试 B：gem5 Barrett sensitivity

目的：收紧 gem5 的抽象 RVV 资源，看 Barrett RVV cycles 是否向 Ara 靠近。

命令：

```bash
/home/derleere/gem5.opt \
  -d results/gem5_sensitivity_20260711/barrett_ldst1 \
  gem5-model/main.py --simd-ldst 1 pmul/bin/bench_barrett

/home/derleere/gem5.opt \
  -d results/gem5_sensitivity_20260711/barrett_fus1 \
  gem5-model/main.py --simd-fus 1 pmul/bin/bench_barrett
```

结果节选，`q~50bit, N=4096`：

| gem5 配置 | RVV cycles | RVV cycles/element | 相对默认 |
|---|---:|---:|---:|
| default `simd_fus=2, simd_ldst=8` | 18482 | 4.5 | 1.00x |
| `simd_ldst=1` | 18482 | 4.5 | 1.00x |
| `simd_fus=1` | 19506 | 4.8 | 1.06x |
| Ara 2-lane RTL | 83459 | 20.4 | 4.52x vs gem5 default |

### 结论

Barrett 对 gem5 的 `simd_ldst` 不敏感，对 `simd_fus` 只有小幅敏感。这说明：

1. Barrett 不是 gem5 向量 load/store FU 数量造成 gap 的好例子；
2. Ara 慢 4.5x/element 更可能来自真实 Ara datapath/dispatch/VRF/流水节奏，而不是简单的 gem5 `simd_ldst=8` 过大；
3. 需要用置换/访存核验证 `simd_ldst` 假设。

## 4. 已完成测试 C：gem5 Automorph sensitivity

Automorph 2D 是置换/访存型 kernel，更适合检验 `simd_ldst` 抽象资源对 speedup 的影响。

命令：

```bash
/home/derleere/gem5.opt \
  -d results/gem5_sensitivity_20260711/automorph_ldst1 \
  gem5-model/main.py --simd-ldst 1 automorph/bin/bench_automorph
```

对照来源：

```text
results/pre_extension_baseline_2026_07/logs/automorph_run.log
```

结果，`N=4096`：

| k | default RVV cycles | default speedup | `simd_ldst=1` RVV cycles | `simd_ldst=1` speedup |
|---:|---:|---:|---:|---:|
| 1 | 2447 | 35.1x | 8749 | 9.8x |
| 3 | 2356 | 36.5x | 8754 | 9.8x |
| 7 | 2406 | 35.7x | 8761 | 9.8x |
| 31 | 2434 | 35.3x | 8753 | 9.8x |
| 257 | 2522 | 34.1x | 8753 | 9.8x |
| 4095 | 2323 | 37.0x | 8759 | 9.8x |

### 结论

这个测试直接支持第二层解释：

```text
对置换/访存型 kernel，gem5 默认 8 个 SIMD load/store FU 会显著放大 RVV speedup。
```

把 `simd_ldst` 从 8 收到 1 后，N=4096 automorph 的 RVV cycles 约增加：

```text
8750 / 2300-2500 = 3.5x-3.8x
```

speedup 从约 35x 降到 9.8x。这个趋势和 Ara 上置换/访存 kernel 加速比较小的现象一致。

## 5. NTT KL/Pease 当前证据

新的 Ara NTT 同算法 smoke 已经跑通：

```text
hardware_baseline/logs/ara_ntt_kl_pease_n256_20260711/run_fhe_ntt_kl_pease.log
```

`N=256`：

| 路径 | scalar cycles | RVV sw cycles | speedup |
|---|---:|---:|---:|
| forward KL | 56559 | 24222 | 2.33x |
| inverse Pease | 53270 | 25721 | 2.07x |

硬件窗口：

| 项目 | cycles |
|---|---:|
| forward + inverse RVV hw-cycles | 45797 |

实现中已经包含 NTT KL/Pease 的关键 RVV 模式：

```text
vsse64, vlse64, vrgather, vmulh, stage buffer swap
```

这说明当前 NTT Ara 加速比较小，不应再优先解释为“算法不一致”。更合理的解释是：

1. 当前 N=256 仍偏小，固定 dispatch / vsetvl / stage 控制成本未完全摊薄；
2. KL/Pease 正好大量使用 strided load/store 和 vrgather；
3. Ara 对这些模式暴露真实硬件成本，而 gem5 默认模型对它们更理想。

## 6. 当前证据链

| 假设 | 证据 | 状态 |
|---|---|---|
| gap 不只是 NTT 算法问题 | Barrett 算术核已有 4.5x RVV cycles/element gap | 已支持 |
| gem5 `simd_ldst=8` 会放大置换/访存 speedup | Automorph `simd_ldst=1` 从 35x 降到 9.8x | 已支持 |
| Barrett gap 不是简单 load/store FU 数量问题 | Barrett `simd_ldst=1` 基本不变 | 已支持 |
| compute FU 数量不是 Barrett gap 主因 | Barrett `simd_fus=1` 仅 1.06x 变慢 | 初步支持 |
| NTT gap 与 strided/gather 真实硬件成本相关 | KL/Pease Ara app 已保留 `vsse64/vlse64/vrgather`，但还缺 gem5 同算法 sensitivity | 待补强 |

## 7. 下一步测试

优先级从高到低：

1. **gem5 NTT KL/Pease sensitivity**
   - 目标：对同一个 `bench_ntt_j_vec` 或一个更轻量 KL/Pease standalone，扫 `--simd-ldst 1`、`--simd-fus 1`。
   - 证明点：NTT 是否像 automorph 一样对 `simd_ldst` 高敏感。

2. **Ara NTT N=512/1024**
   - 目标：确认 N 增大后 Ara speedup 是否上升。
   - 证明点：当前 N=256 speedup 小是否部分来自 fixed overhead 没摊薄。

3. **Ara microbench 拆分**
   - unit-stride load/store + Barrett；
   - strided load/store；
   - vrgather；
   - vlse/vsse + vrgather 组合。
   - 证明点：把 Ara 慢的部分分解到 VLSU、slide/gather、compute 哪一类。

4. **保持两套口径**
   - gem5：高性能 O3 RVV 软件可比 baseline；
   - Ara：未扩展真实 RTL hardware baseline。
   - 不再要求二者绝对 speedup 接近，而是用 sensitivity 和 microbench 解释差异来源。
