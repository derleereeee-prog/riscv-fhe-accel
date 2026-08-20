# Ara2 未扩展 RTL Hello World Baseline

日期：2026-07-08

## 目的

这份记录只证明一件事：

> 未修改 Ara2 RTL 的 `config=2_lanes` Verilator flow 可以成功运行一个最小 RISC-V 程序。

它不是 FHE benchmark，也不是 RVV 性能结果。

## 平台

| 项 | 内容 |
|---|---|
| RTL | Ara2 未修改 RTL |
| scalar core | CVA6 |
| vector config | `2_lanes` |
| VLEN | 2048 |
| simulator | Verilator 5.020 |
| app | `hello_world` |
| app ELF | `external_repos/ara/apps/bin/hello_world` |
| sim binary | `external_repos/ara/hardware/build/verilator/Vara_tb_verilator` |

## 编译 app

```bash
cd external_repos/ara/apps
make bin/hello_world config=2_lanes \
  RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu' \
  RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump \
  RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip
```

## 生成 Verilator 仿真器

Debian Verilator 需要临时 `VERILATOR_ROOT`：

```bash
mkdir -p /tmp/verilator-root
ln -sfn /usr/share/verilator/bin /tmp/verilator-root/bin
ln -sfn /usr/share/verilator/include /tmp/verilator-root/include
ln -sfn /usr/share/verilator/examples /tmp/verilator-root/examples
ln -sfn /usr/bin/verilator_bin /tmp/verilator-root/verilator_bin
```

生成命令：

```bash
cd external_repos/ara/hardware
VERILATOR_ROOT=/tmp/verilator-root make verilate config=2_lanes veril_path=/usr/bin
```

## 运行 RTL 仿真

```bash
cd external_repos/ara/hardware
VERILATOR_ROOT=/tmp/verilator-root app=hello_world make simv config=2_lanes veril_path=/usr/bin
```

关键输出：

```text
Ariane says Hello!
Core Test *** SUCCESS *** (tohost = 0)
Received $finish() from Verilog, shutting down simulation.

Simulation statistics
=====================
Executed cycles:  4e8
Wallclock time:   0.487 s
Simulation speed: 2579.06 cycles/s (2.57906 kHz)
```

## 解释

这个结果说明：

- Ara2 RTL 依赖完整。
- `2_lanes` 配置可以被 Verilator elaboration 和 C++ 编译。
- testbench 可以 preload RISC-V ELF 到 DRAM。
- CVA6/Ara SoC 可以执行程序并通过 tohost 正常结束。

这个结果还不能说明：

- RVV vector datapath 已经被 exercised。
- cycle 数可以作为性能基线。
- FHE kernel 在 Ara 上已经可运行。

下一步应该选择一个最小 RVV app，确认 vector 指令路径、cycle/trace 统计方式，然后再进入 FHE-like microkernel。
