# Ara2 Bring-up 状态记录

日期：2026-07-08

## 目标

建立 ISA/硬件扩展前的原始 RVV 硬件 baseline。

当前主平台候选是未修改的 Ara2 RTL，而不是旧的 gem5 软件 benchmark。

## 当前结论

Ara2 `config=2_lanes` 的最小 RTL bring-up 已经跑通：

- app 编译成功：`external_repos/ara/apps/bin/hello_world`
- 硬件依赖 checkout 成功：`external_repos/ara/hardware/deps`
- Verilator 仿真器生成成功：`external_repos/ara/hardware/build/verilator/Vara_tb_verilator`
- `hello_world` RTL 仿真成功结束，testbench 报 `Core Test *** SUCCESS ***`
- `dotproduct` RVV app RTL 仿真成功结束，app 内部 scalar/vector 对照检查通过
- Ara 官方 `benchmark.sh ci dotproduct` 已跑通，确认 `[hw-cycles]` 性能计数口径可用

这说明我们已经有了一个可运行的未扩展 Ara2 RTL baseline flow。`hello_world` 确认了工具链、RTL elaboration、仿真器生成、ELF preload、tohost 结束机制；`dotproduct` 进一步确认了 RVV vector datapath 可以被真实 app exercise。

## 已完成

### 1. Ara2 仓库已放置

路径：

`external_repos/ara`

Ara 主仓库当前状态干净。

### 2. app 编译路线已打通

默认 Ara app flow 会使用：

`external_repos/ara/install/riscv-llvm/bin/clang`

但本机没有 Ara 自带 LLVM install。当前使用系统 clang + RISC-V Linux sysroot 编译 `hello_world`：

```bash
cd external_repos/ara/apps
make bin/hello_world config=2_lanes \
  RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu' \
  RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump \
  RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip
```

结果：

- `external_repos/ara/apps/bin/hello_world` 成功生成。
- ELF 是 RISC-V 64-bit 静态链接可执行文件。

### 3. Bender 和硬件依赖已完成

Bender 版本：

```text
bender 0.31.0
```

Bender binary 当前放在：

`external_repos/ara/hardware/bender`

硬件依赖目录：

`external_repos/ara/hardware/deps`

已 checkout：

- `apb`
- `axi`
- `common_cells`
- `common_verification`
- `cva6`
- `fpnew`
- `fpu_div_sqrt_mvp`
- `tech_cells_generic`

由于本机全局 proxy 指向不可用的 `127.0.0.1:7890`，checkout 时需要临时绕开代理和全局 gitconfig：

```bash
cd external_repos/ara/hardware
env HTTP_PROXY= HTTPS_PROXY= http_proxy= https_proxy= ALL_PROXY= all_proxy= GIT_CONFIG_GLOBAL=/dev/null make checkout
make apply-patches
```

### 4. Verilator RTL 仿真器已生成

系统 Verilator：

```text
Verilator 5.020 2024-01-01 rev (Debian 5.020-1)
```

Debian 包的 `verilator_bin` 实际在 `/usr/bin/verilator_bin`，但 Ara hierarchical Verilator flow 会通过 `VERILATOR_ROOT/verilator_bin` 找内部二进制。当前使用临时 workaround：

```bash
mkdir -p /tmp/verilator-root
ln -sfn /usr/share/verilator/bin /tmp/verilator-root/bin
ln -sfn /usr/share/verilator/include /tmp/verilator-root/include
ln -sfn /usr/share/verilator/examples /tmp/verilator-root/examples
ln -sfn /usr/bin/verilator_bin /tmp/verilator-root/verilator_bin
```

生成仿真器命令：

```bash
cd external_repos/ara/hardware
VERILATOR_ROOT=/tmp/verilator-root make verilate config=2_lanes veril_path=/usr/bin
```

产物：

`external_repos/ara/hardware/build/verilator/Vara_tb_verilator`

### 5. `hello_world` RTL 仿真已通过

运行命令：

```bash
cd external_repos/ara/hardware
VERILATOR_ROOT=/tmp/verilator-root app=hello_world make simv config=2_lanes veril_path=/usr/bin
```

关键输出：

```text
Ariane says Hello!
[2512] -Info: ara_tb_verilator.sv:51: TOP.ara_tb_verilator: Core Test *** SUCCESS *** (tohost = 0)
Received $finish() from Verilog, shutting down simulation.

Simulation statistics
=====================
Executed cycles:  4e8
Wallclock time:   0.487 s
Simulation speed: 2579.06 cycles/s (2.57906 kHz)
```

注意：`hello_world` 输出里的 `[hw-cycles]: 0` 不能当作有效性能数据。这里真正有意义的是 RTL flow 成功跑通、tohost 正常退出、testbench 给出 success。

### 6. `dotproduct` RVV RTL 仿真已通过

`dotproduct` 需要生成测试数据，数据脚本依赖 `numpy`。当前使用项目内 venv：

```bash
python3 -m venv .venv-ara
env HTTP_PROXY= HTTPS_PROXY= http_proxy= https_proxy= ALL_PROXY= all_proxy= .venv-ara/bin/pip install numpy
```

编译命令：

```bash
cd external_repos/ara/apps
make bin/dotproduct config=2_lanes \
  PYTHON=/home/derleere/NTT-RVV-project/.venv-ara/bin/python \
  RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu' \
  RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump \
  RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip
```

运行命令：

```bash
cd external_repos/ara/hardware
VERILATOR_ROOT=/tmp/verilator-root app=dotproduct make simv config=2_lanes veril_path=/usr/bin
```

关键输出：

```text
Calulating 64b dotp with vectors with length = 8
Vector runtime: 152
Scalar runtime: 215
...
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

`dotproduct.dump` 中确认存在 RVV 指令：

```text
vsetvli
vle64.v / vle32.v / vle16.v / vle8.v
vmul.vv
vredsum.vs
vmv.x.s
```

### 7. 官方 `[hw-cycles]` benchmark flow 已验证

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

得到 `dotproduct_2_bar_plots.benchmark`：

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

该 flow 使用 Ara testbench 的 `[hw-cycles]` 作为主性能计数，同时用 app 内部 `[sw-cycles]` 做 sanity check。

计数口径已单独记录在：

`hardware_baseline/ARA2_CYCLE_COUNTING_METHOD.md`

## 当前工具状态

| 工具 | 状态 |
|---|---|
| `verilator` | 已有，5.020 |
| `ninja` | 已有，1.11.1 |
| `flex` | 已有，2.6.4 |
| `bison` | 已有，3.8.2 |
| `cargo/rustc` | 已有，rustup stable 1.96.1 |
| `bender` | 已有，0.31.0 |
| `clang` | 已有，Ubuntu clang 18.1.3 |
| `cmake` | 已有，4.3.2 |
| `make` | 已有，GNU Make 4.3 |
| `questa/vsim` | 缺失，但当前 Verilator flow 不需要 |

## 下一步

下一步不应该直接跑 OpenFHE。

建议顺序：

1. 设计最小 FHE-like microkernel，例如 modular multiply、permutation、NTT butterfly。
2. 按 Ara `.bmark` 风格组织 microkernel benchmark。
3. 使用 `[hw-cycles]` 建立 ISA 扩展前的硬件 baseline。

## 当前判断

Ara2 bring-up 的第一关已经过了，RVV app 已经能在未修改 RTL 上跑通，官方 `[hw-cycles]` benchmark 口径也已验证。现在的工作重点转向“哪些 FHE-like microkernel 能代表 ISA 扩展前的硬件 baseline”。
