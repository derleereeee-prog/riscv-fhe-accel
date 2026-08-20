# Ara2 Cycle / Benchmark 计数口径

日期：2026-07-08

本文档只回答一个问题：

> 在 Ara2 未扩展 RTL 上，后续 benchmark 应该相信哪个 cycle 数？

## 1. 三种 cycle 数

Ara 当前 flow 里至少会出现三种和 cycle 有关的数字。

### 1.1 app 内部 `start_timer()` / `stop_timer()`

位置：

- `external_repos/ara/apps/common/runtime.h`

实现方式：

```c
asm volatile("fence; csrr %[cycle_count], cycle" : [cycle_count] "=r"(cycle_count));
```

含义：

- 读 RISC-V `cycle` CSR。
- `start_timer()` 记录负的当前 cycle。
- `stop_timer()` 再加当前 cycle。
- `fence` 用于避免最后的 vector store 还没完成就读 cycle。

适合用途：

- 程序内部粗略测量某段代码。
- 和硬件 counter 做 sanity check。

限制：

- 它包含 scalar 端读 CSR、函数调用、控制流、可能的 cache 状态影响。
- 对很短的 vector kernel，测量开销会变得明显。

### 1.2 testbench `Executed cycles`

位置：

- Verilator C++ simulation controller 输出。

例子：

```text
Simulation statistics
=====================
Executed cycles:  b211
```

含义：

- 整个仿真从 reset/boot/preload 后开始跑到 `$finish` 的总仿真周期。
- 包含程序启动、printf、scalar control、benchmark 之外的所有东西。

适合用途：

- 判断仿真是否正常结束。
- 估计 Verilator 仿真速度。

限制：

- 不适合作为 kernel performance baseline。
- 不是单个 vector kernel 的周期数。

### 1.3 testbench `[hw-cycles]`

位置：

- `external_repos/ara/hardware/tb/ara_testharness.sv`
- `external_repos/ara/hardware/tb/ara_tb_verilator.sv`

核心逻辑：

- `runtime_cnt_q` 是 testbench 内部的 vector runtime counter。
- 软件写 `hw_cnt_en_reg = 1` 后，counter 才允许启动。
- counter 在第一个 vector instruction dispatch 到 Ara 时开始。
- 在没有新的 vector instruction 且 Ara 回到 idle 后，`runtime_buf_q` 被更新。
- testbench 结束时打印：

```text
[hw-cycles]: ...
```

适合用途：

- Ara 官方 benchmark flow 的主要性能数字。
- 对短 vector kernel 比 app 内部 `cycle` CSR 更稳。

限制：

- 要求一次程序运行只测一个 benchmark kernel。
- benchmark 代码必须启用 `HW_CNT_READY`。
- 需要确保 kernel 结束后 Ara 已 idle，通常依赖 `fence` 和结果依赖。

## 2. 为什么普通 `dotproduct/main.c` 不够

之前直接运行：

```bash
VERILATOR_ROOT=/tmp/verilator-root app=dotproduct make simv config=2_lanes veril_path=/usr/bin
```

可以证明 RVV app 能跑通，但它不是 Ara 官方性能 benchmark 口径。

原因：

- 它在一次程序里跑多个 dtype 和多个 avl。
- 它没有使用 `HW_CNT_READY` 包住单个 kernel。
- 因此 testbench 打印的 `[hw-cycles]` 是 0。
- 输出里的 `Vector runtime` 来自 app 内部 `cycle` CSR，只适合 sanity check。

结论：

普通 app 可以用于功能 bring-up，但不能直接作为后续 ISA 扩展前的性能 baseline。

## 3. 官方 benchmark wrapper

Ara 官方 benchmark 使用：

- `external_repos/ara/apps/benchmarks/main.c`
- `external_repos/ara/apps/benchmarks/benchmark/*.bmark`
- `external_repos/ara/scripts/benchmark.sh`

以 `dotproduct.bmark` 为例：

- 先 warm cache。
- 设置 `HW_CNT_READY`。
- 只执行一个 dtype、一个 vsize 的 dotproduct kernel。
- 用 `start_timer()` / `stop_timer()` 得到 `[sw-cycles]`。
- testbench 同时得到 `[hw-cycles]`。
- `scripts/check_cycles.py` 检查两者是否相差过大。
- `scripts/performance.py` 根据 `[hw-cycles]` 算 OP/cycle。

因此，后续我们写 FHE-like microkernel 时，应该仿照 `.bmark` 的结构，而不是直接复用普通 app 的 main。

## 4. 本次验证：官方 dotproduct benchmark

运行命令：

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

结果文件：

- `external_repos/ara/dotproduct_2.benchmark`
- `external_repos/ara/dotproduct_2_bar_plots.benchmark`
- `external_repos/ara/benchmark_errors_20260708023503.rpt`

`benchmark_errors_20260708023503.rpt` 只有：

```text
kernel: dotproduct
```

没有记录错误。

### 4.1 `[hw-cycles]` 结果

`dotproduct_2_bar_plots.benchmark`：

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

### 4.2 performance 结果

`dotproduct_2.benchmark`：

```text
4 0.14545454545454545
8 0.25396825396825395
16 0.3950617283950617
32 0.5423728813559322
64 0.6701570680628273
128 0.7596439169139466
256 0.8126984126984127
512 0.8729752770673487
```

字段含义：

```text
vsize OP_per_cycle
```

这里的 OP/cycle 来自 `scripts/performance.py`，对 dotproduct 使用：

```text
2 * size / hw_cycles
```

## 5. 后续 baseline 规则

后续硬件/ISA 扩展前 baseline 应采用以下规则：

1. 功能 bring-up 可以用普通 app。
2. 性能 baseline 应使用 `.bmark` 风格：一次运行只测一个 kernel。
3. 主要性能数字使用 `[hw-cycles]`。
4. 同时打印 `[sw-cycles]`，用于 sanity check。
5. testbench `Executed cycles` 只记录为仿真统计，不作为 kernel cycle。
6. 若需要波形/行为定位，再打开 `vcd_dump` 或 Verilator trace。

## 6. 对 FHE-like microkernel 的要求

下一步写 FHE-like microkernel 时，应直接按 Ara benchmark 风格组织：

- `apps/benchmarks/benchmark/fhe_xxx.bmark` 或独立等价结构；
- 生成 deterministic input data；
- warm cache 可选，但必须明确记录；
- `HW_CNT_READY` 后只执行一个被测 kernel；
- 输出 `[sw-cycles]`；
- 依赖 testbench 输出 `[hw-cycles]`。

优先 microkernel：

- modular multiply / Barrett reduction；
- permutation / slide / indexed load-store；
- NTT butterfly；
- keyswitch layout transform。
