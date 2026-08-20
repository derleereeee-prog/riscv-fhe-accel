# Ara2 未扩展 RTL Dotproduct RVV Baseline

日期：2026-07-08

## 目的

这份记录证明：

> 未修改 Ara2 RTL 的 `config=2_lanes` Verilator flow 可以运行一个真实包含 RVV 指令的 app。

这比 `hello_world` 更进一步，因为 `dotproduct` 会执行 vector load、vector multiply、vector reduction 等指令。

## 平台

| 项 | 内容 |
|---|---|
| RTL | Ara2 未修改 RTL |
| scalar core | CVA6 |
| vector config | `2_lanes` |
| VLEN | 2048 |
| simulator | Verilator 5.020 |
| app | `dotproduct` |
| app ELF | `external_repos/ara/apps/bin/dotproduct` |
| sim binary | `external_repos/ara/hardware/build/verilator/Vara_tb_verilator` |

## 编译依赖

`dotproduct` 的数据生成脚本需要 `numpy`。当前在项目内 venv 安装：

```bash
python3 -m venv .venv-ara
env HTTP_PROXY= HTTPS_PROXY= http_proxy= https_proxy= ALL_PROXY= all_proxy= .venv-ara/bin/pip install numpy
```

## 编译 app

```bash
cd external_repos/ara/apps
make bin/dotproduct config=2_lanes \
  PYTHON=/home/derleere/NTT-RVV-project/.venv-ara/bin/python \
  RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu' \
  RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump \
  RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip
```

编译过程中 `numpy` 会报告整数溢出 warning，这是生成定宽整数测试数据时的 wraparound 行为；本次不作为错误处理。

编译产物：

- `external_repos/ara/apps/bin/dotproduct`
- `external_repos/ara/apps/bin/dotproduct.dump`
- `external_repos/ara/apps/dotproduct/data.S`

其中 `data.S` 是生成文件，Ara 仓库会把它显示为 untracked。

## RVV 指令确认

`dotproduct.dump` 中能看到实际 RVV 指令，例如：

```text
vsetvli
vle64.v
vle32.v
vle16.v
vle8.v
vmul.vv
vredsum.vs
vmv.x.s
```

因此这个 app 可以作为“vector datapath 已被 exercised”的 sanity baseline。

## 运行 RTL 仿真

```bash
cd external_repos/ara/hardware
VERILATOR_ROOT=/tmp/verilator-root app=dotproduct make simv config=2_lanes veril_path=/usr/bin
```

关键输出：

```text
==========
=  DOTP  =
==========

Calulating 64b dotp with vectors with length = 8
Vector runtime: 152
Scalar runtime: 215
Calulating 64b dotp with vectors with length = 64
Vector runtime: 224
Scalar runtime: 758
Calulating 32b dotp with vectors with length = 8
Vector runtime: 752
Scalar runtime: 208
Calulating 32b dotp with vectors with length = 64
Vector runtime: 156
Scalar runtime: 578
Calulating 16b dotp with vectors with length = 8
Vector runtime: 753
Scalar runtime: 218
Calulating 16b dotp with vectors with length = 64
Vector runtime: 123
Scalar runtime: 505
Calulating 8b dotp with vectors with length = 8
Vector runtime: 755
Scalar runtime: 231
Calulating 8b dotp with vectors with length = 64
Vector runtime: 105
Scalar runtime: 471
Calulating 8b dotp with vectors with length = 512
Vector runtime: 230
Scalar runtime: 3048
SUCCESS.
Core Test *** SUCCESS *** (tohost = 0)

Simulation statistics
=====================
Executed cycles:  b211
Wallclock time:   18.455 s
Simulation speed: 2470.06 cycles/s (2.47006 kHz)
```

## 解释

这个结果说明：

- 未修改 Ara2 RTL 可以运行真实 RVV app。
- `2_lanes` 配置下 vector load、multiply、reduction 路径至少功能上可用。
- app 内部 scalar/vector 对照检查通过。

这个结果还不能直接作为 FHE 论文里的最终 baseline：

- dotproduct 不是 FHE kernel。
- app 内部 `Vector runtime` 是程序读 timer 得到的局部 runtime，后续要确认 timer 语义。
- testbench 的 `Executed cycles: b211` 是整体仿真统计，后续要统一转换和记录格式。

## 官方 benchmark 口径补充

后续性能 baseline 不应使用普通 `dotproduct/main.c` 的 `Vector runtime` 作为主数据，而应使用 Ara 官方 `.bmark` wrapper 的 `[hw-cycles]`。

已验证官方 dotproduct benchmark flow：

```bash
cd external_repos/ara
env PATH="/home/derleere/NTT-RVV-project/.venv-ara/bin:$PATH" \
  VERILATOR_ROOT=/tmp/verilator-root \
  config=2_lanes \
  veril_path=/usr/bin \
  RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu' \
  RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump \
  RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip \
  ./scripts/benchmark.sh ci dotproduct
```

`dotproduct_2_bar_plots.benchmark` 结果：

```text
[dotproduct]: 2 4 8 55
[dotproduct]: 2 8 8 63
[dotproduct]: 2 16 8 81
[dotproduct]: 2 32 8 118
[dotproduct]: 2 64 8 191
[dotproduct]: 2 128 8 337
[dotproduct]: 2 256 8 630
[dotproduct]: 2 512 8 1173
```

字段含义：

```text
[kernel]: lanes vsize sew_bytes hw_cycles
```

完整计数解释见：

`hardware_baseline/ARA2_CYCLE_COUNTING_METHOD.md`

下一步应建立 FHE-like microkernel，而不是直接搬 OpenFHE：

- modular multiply / Barrett reduction；
- permutation / slide / indexed load-store；
- NTT butterfly；
- keyswitch 中的 layout transform 小核。
