# Ara2 EvalRotate 与小任务基线记录

日期：2026-07-09

## 1. 今天早上的有效结果

今天有效跑通的是 Ara2 上的 `fhe_evalrotate_like`。

这不是完整 OpenFHE 的 `EvalRotate`，而是为了 Ara bare-metal 环境整理出来的 composite workload，用来覆盖：

- automorphism / permutation-like 数据重排；
- copy/layout；
- FastKSCoreExt-like digit/key accumulation；
- ApproxModDown-like final step。

本次配置：

- Ara 配置：`2_lanes_512`
- app：`fhe_evalrotate_like`
- 规模：`N=4096`
- `k=257`
- `digits=2`
- `towers=2`
- `sizeQ=3`

日志位置：

```text
hardware_baseline/logs/ara_evalrotate_n4096_20260709_103409/run_fhe_evalrotate_like.log
```

结果：

```text
[scalar-sw-cycles]: 3221141
[sw-cycles]:        1779288
[hw-cycles]:        1622455
Core Test *** SUCCESS ***
Wallclock time:     2139.05 s
Simulation speed:   2360.91 cycles/s
```

结论：

- `fhe_evalrotate_like` 已经能在 Ara RTL 仿真上跑通；
- 这个结果可以作为后续 RVV-based extension 前的一个 composite baseline；
- 它比单独的 Barrett / NTT / copy 这类微核更接近 `EvalRotate = automorphism + keyswitch` 的结构；
- 但它仍然是 synthetic workload，不等于完整 OpenFHE runtime 里的端到端 `EvalRotate`。

## 2. 今天没有完成的重任务

之前一起启动过的两个重 workload：

- `fhe_matvec_like`
- `fhe_tfhe_bootstrap_like`

它们都进入过 Ara 仿真，但没有得到完成结果。已有日志只停在：

```text
Simulation running, end by pressing CTRL-c.
```

所以目前不能把它们写成性能结果。

当前状态：

- `fhe_matvec_like`：未完成；
- `fhe_tfhe_bootstrap_like`：未完成；
- 暂时不继续跑这两个大任务。

## 3. 接下来先跑的小任务

接下来先跑小/中粒度任务，用来补 Ara2 baseline 的细颗粒度分布。

优先对象：

- `fhe_barrett`
- `fhe_ntt_bfly`
- `fhe_auto_precomp`
- `fhe_copy_layout`
- `fhe_fastks_inner`
- `fhe_moddown_step`
- `fhe_modadd_direct`
- `fhe_poly_mac_direct`
- `fhe_signed_decomp_direct`
- `fhe_switch_crt_basis_direct`
- `fhe_evaladd_like`
- `fhe_evalmult_pt_like`

这些任务的目的不是替代 workload，而是回答：

- 哪些路径主要是 vector arithmetic；
- 哪些路径主要是 vector memory / layout movement；
- 哪些路径更接近 permutation / gather / shuffle；
- 后续硬件扩展应该优先解释哪个瓶颈。

注意：

- 如果某些 app 因为 ELF/data 超过 Ara testbench 的 1MiB preload 窗口而失败，先记录为 bring-up / memory footprint 问题；
- 不把 preload 失败当成性能结果；
- 不再重复跑已经完成的 `fhe_evalrotate_like`，除非后面修改了代码或规模。

## 4. 小任务运行结果

本轮没有再跑 `fhe_matvec_like` 和 `fhe_tfhe_bootstrap_like` 这两个重任务。

默认规模跑通的任务：

| app | 规模 | scalar-sw-cycles | sw-cycles | hw-cycles | wallclock |
|---|---:|---:|---:|---:|---:|
| `fhe_barrett` | `N=4096` | 588915 | 83548 | 83457 | 310.459 s |
| `fhe_ntt_bfly` | 默认 | 256339 | 83516 | 83467 | 198.814 s |
| `fhe_auto_precomp` | `N=4096, k=257` | 100455 | 26694 | 26635 | 80.766 s |
| `fhe_copy_layout` | `N=4096, sizePart=3, sizeComp=5` | 319835 | 104658 | 104539 | 450.396 s |
| `fhe_moddown_step` | `N=4096, sizeQ=7` | 1497733 | 753665 | 753307 | 1210.09 s |

轻量参数跑通的任务：

| app | 规模 | scalar-sw-cycles | sw-cycles | hw-cycles | wallclock |
|---|---:|---:|---:|---:|---:|
| `fhe_modadd_direct` | `N=1024, reps=8` | 381490 | 72273 | 72206 | 92.066 s |
| `fhe_evaladd_like` | `N=1024, towers=7, reps=8` | 1380176 | 253883 | 253752 | 344.845 s |
| `fhe_signed_decomp_direct` | `N=1024, digitsG2=4, reps=16` | 1830980 | 1243262 | 1243144 | 596.377 s |
| `fhe_evalmult_pt_like` | `N=256, stages=6, reps=1` | 434098 | 69683 | 68511 | 233.234 s |
| `fhe_poly_mac_direct` | `N=256, diags=16, reps=1` | 487063 | 100247 | 99053 | 257.751 s |
| `fhe_fastks_inner` | `N=256, digits=1, towers=2` | 34419 | 5690 | 5561 | 27.965 s |

失败或中断的任务：

| app | 参数 | 状态 | 说明 |
|---|---:|---|---|
| `fhe_modadd_direct` | 默认 `N=4096, reps=256` | 手动中断 | 对 RTL 来说过重，不适合作为今晚“小任务”批次。 |
| `fhe_evalmult_pt_like` | `N=1024, reps=4` | 手动中断 | 进入仿真但过久，后改用 `N=256, reps=1` smoke run。 |
| `fhe_switch_crt_basis_direct` | `N=1024, reps=8` | 手动中断 | 进入仿真但过久，后改用 `N=512, reps=1`。 |
| `fhe_switch_crt_basis_direct` | `N=512, reps=1` | 运行失败 | scalar 部分完成后 testbench 报 `tohost = 8`，没有得到 vector sw/hw cycle。 |

日志目录：

```text
hardware_baseline/logs/ara_small_20260709_213648
hardware_baseline/logs/ara_small_light_20260709_224718
hardware_baseline/logs/ara_small_light2_20260709_231337
hardware_baseline/logs/ara_small_smoke_20260709_235136
```

## 5. 初步观察

这批结果已经能说明几个方向：

1. `fhe_moddown_step` 明显重于 Barrett / NTT butterfly / copy layout，是 keyswitch 后段里值得继续盯的路径。
2. `fhe_copy_layout` 不是纯粹可以忽略的开销；它的 `hw-cycles` 已经超过单独 Barrett / NTT butterfly。
3. `fhe_signed_decomp_direct` 即使用轻量参数也很重，说明 decomposition 相关路径后续需要单独看。
4. `fhe_fastks_inner` 在 smoke 参数下很快，但这不代表默认 `N=4096, digits=3, towers=8` 很轻；它需要后续单独长跑或做规模外推。
5. `fhe_switch_crt_basis_direct` 当前 direct-port 版本还没有跑通，需要先检查 vector 实现或测试输入，而不是直接拿它做性能结论。

## 6. 代码状态说明

为了跑轻量参数，本轮把几个 Ara app 的 `N/REPS/TOWERS/DIGITS` 默认值改成可以通过 `ENV_DEFINES` 覆盖。

默认值没有变。  
跑完 smoke 后，相关 `bin/*` 已重新按默认参数编译回去，避免后续误用轻量 binary。
