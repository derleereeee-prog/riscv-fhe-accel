# Ara2 未扩展硬件 Baseline Bring-up 计划

日期：2026-07-08

本文档只讨论一件事：如何建立 **ISA/硬件扩展前的原始 RVV 硬件 baseline**。

这不是复跑之前的 gem5 软件实验。之前的软件实验已经回答了“哪些 FHE 算子在 RVV 软件上重要”。现在要回答的是：

> 在一个未修改的 RVV RTL/微架构上，原始硬件 baseline 是什么？

## 1. 当前结论

主 baseline 候选：Ara2。

理由：

- Ara 是公开 RVV 1.0 vector coprocessor RTL。
- 它接在 CVA6 scalar core 后面，结构上符合“RVV-based hardware extension”的故事。
- 它有 lane、VRF、VLSU、SLDU、MASKU、dispatcher/sequencer 等真实硬件块。
- 它支持 2/4/8/16 lanes 配置。
- 它有 app、Spike、Questa、Verilator、ideal dispatcher、VCD dump 等 flow。

DUTH `RISC-V-Vector-Processor` 暂时不作为主 baseline。它是 permutation unit 专题参考。

## 2. 当前仓库状态

Ara 本地路径：

`external_repos/ara`

当前是浅克隆主仓库，Ara 主仓库自身保持干净。

硬件依赖已经通过 Bender checkout 到：

`external_repos/ara/hardware/deps`

当前已存在：

- `apb`
- `axi`
- `common_cells`
- `common_verification`
- `cva6`
- `fpnew`
- `fpu_div_sqrt_mvp`
- `tech_cells_generic`

Ara 自带的大型 toolchain submodule 仍未初始化，但第一阶段已经不需要它们：`hello_world` app 编译和 `2_lanes` Verilator RTL 仿真已经跑通。

## 3. Ara Flow 拆解

Ara 的 flow 分成四层，不应该混在一起：

| 层级 | 目的 | 主要命令/目录 | 是否第一步需要 |
|---|---|---|---|
| App 编译 | 编译 bare-metal RVV app | `external_repos/ara/apps` | 需要 |
| Spike/trace | 功能模拟或生成 ideal dispatcher trace | `make bin/<app>.spike`, `make bin/<app>.ideal` | 可能需要 |
| RTL 仿真 | 在未修改 Ara RTL 上跑 app | `external_repos/ara/hardware`, `make verilate`, `make simv` | 需要 |
| PPA/功耗 | 面积、时序、VCD activity | VCD dump / synthesis flow | 后续需要 |

第一阶段只要打通 app 编译 + RTL 仿真，不急着碰 PPA。

## 4. 最小 Bring-up 目标

第一目标不是 FHE。

第一目标是：

> 在未修改 Ara2 RTL 上，跑通一个最小 RVV/非 RVV app，确认我们能得到 cycle/performance 输出或 trace。

当前状态：

1. `hello_world`
   - 目的：确认 app 编译、preload、仿真基本 flow。
   - 不证明 RVV 性能。
   - 状态：已完成。

2. 一个已有简单 RVV app
   - 候选：`dotproduct`、`imatmul`、`vfredsum`、`rvv-bench`。
   - 目的：确认 vector instruction 真的进入 Ara。
   - 状态：`dotproduct` 已完成。

3. Ara 官方 benchmark wrapper
   - 目的：确认 `[hw-cycles]` 能作为 kernel baseline 计数口径。
   - 状态：`benchmark.sh ci dotproduct` 已完成。

4. 自己写一个极小 FHE-like kernel
   - Barrett modular multiply microkernel。
   - Automorphism permutation microkernel。
   - NTT butterfly microkernel。
   - 状态：下一步。

`rvv-bench` 暂时不是第一优先级。它适合后续做 RVV 指令级 microbench，尤其关注 multiply、load/store、permutation；但当前更重要的是按 Ara `.bmark` 口径建立 FHE-like workload。

## 5. 首选 Ara 配置

不要一开始就用最大配置。

建议先按这个顺序：

| 配置 | 用途 |
|---|---|
| `config=2_lanes` | 第一硬件 baseline。更接近 edge/area 故事，仿真成本较低。 |
| `config=4_lanes` | 默认配置，对照 Ara 默认文档和 flow。 |
| `config=8_lanes/16_lanes` | 后续 scalability，不是第一阶段。 |

注意：Ara 的默认配置不是我们 gem5 的 VLEN=512。

Ara 默认保持约 1024-bit per lane：

| 配置 | lanes | VLEN |
|---|---:|---:|
| `2_lanes` | 2 | 2048 |
| `4_lanes` | 4 | 4096 |
| `8_lanes` | 8 | 8192 |
| `16_lanes` | 16 | 16384 |

所以 Ara2 baseline 不是拿来直接复现 gem5 VLEN=512 数字，而是建立真实硬件 baseline。

## 6. 需要确认的依赖

从 Ara 文档看，可能需要：

- Bender：拉取硬件 IP dependencies。
- Verilator：RTL simulation。
- Ara 自带 LLVM toolchain：编译 bare-metal RVV app。
- Spike：功能模拟和 ideal dispatcher trace。

关键问题：

1. 本机是否已有可用 Verilator？
2. 是否必须编译 Ara 自带 LLVM，还是可以用系统已有 clang 编译 Ara app？
3. Bender checkout 需要拉哪些硬件仓库？
4. `rvv-bench` 是否必须初始化 submodule？
5. `simv` 是否能直接给 cycle count，还是需要读 transcript/trace？

这些应该先确认，再下载/编译大型依赖。

## 7. 不要做的事

现在不要做：

- 不要复跑旧 gem5 软件 benchmark。
- 不要把 OpenFHE 端到端直接搬到 Ara。
- 不要设计新 ISA 指令。
- 不要修改 Ara RTL。
- 不要把 DUTH permutation unit 当主 baseline。

## 8. 第一批可接受输出

第一批硬件 baseline 输出应该长这样：

```text
Platform: Ara2 unmodified RTL
Config: 2_lanes
VLEN: 2048
Simulator: Verilator simv
App: hello_world / dotproduct / rvv-bench subset
Command: ...
Output: ...
Cycle metric: ...
Status: pass/fail
```

如果 cycle metric 暂时拿不到，也要记录：

- app 是否成功结束；
- 是否执行 vector instructions；
- 是否生成 trace；
- 是否可以用 waveform/打印统计补充。

## 9. 下一步执行清单

下一步应按顺序做：

1. 检查本机工具：
   - `verilator --version`
   - `clang --version`
   - `cmake --version`
   - `ninja --version`
   - `make --version`

   当前检查结果：

   | 工具 | 状态 |
   |---|---|
   | `verilator` | 已有，Verilator 5.020 |
   | `clang` | 已有，Ubuntu clang 18.1.3 |
   | `cmake` | 已有，4.3.2 |
   | `ninja` | 已有，1.11.1 |
   | `make` | 已有，GNU Make 4.3 |
   | `flex` | 已有，2.6.4 |
   | `bison` | 已有，3.8.2 |

2. 尝试只编译 Ara app，不碰 RTL：
   - 先读 `apps/common/runtime.mk`。
   - 判断是否可以用外部 clang 覆盖 `LLVM_INSTALL_DIR` 或 `RISCV_CC`。
   - 尝试 `cd external_repos/ara/apps && make bin/hello_world config=2_lanes`。

   当前尝试结果：

   - 默认 dry-run 显示 Ara app 会使用 `external_repos/ara/install/riscv-llvm/bin/clang`。
   - 覆盖为系统 `clang` 但不加 target 会失败，因为 clang 默认 target 是 x86_64。
   - 覆盖为 `clang --target=riscv64-unknown-elf` 后，RISC-V 参数被接受，但编译 `hello_world/main.c` 时缺少 bare-metal C headers：`string.h` not found。
   - 覆盖为 `clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu` 后，`hello_world` 可以成功编译成 RISC-V ELF。

   当前结论：app 编译暂时可以绕过 Ara 自带 LLVM/newlib，使用系统 clang 18 + `/usr/riscv64-linux-gnu` sysroot。后续如果遇到更复杂 RVV app 的 libc/ABI 问题，再回到 Ara 官方 toolchain 路线。

   已验证命令：

   ```bash
   cd external_repos/ara/apps
   make bin/hello_world config=2_lanes \
     RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu' \
     RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump \
     RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip
   ```

   产物：

   `external_repos/ara/apps/bin/hello_world`

3. 如果 app 编译失败是因为 toolchain/submodule 缺失：
   - 记录缺失项。
   - 再决定是否初始化 `toolchain/riscv-llvm` 或用现有工具链替代。

4. 初始化硬件依赖：
   - `cd external_repos/ara/hardware`
   - `make checkout`
   - `make apply-patches`

   当前状态：已完成。

   注意：本机全局 git/http proxy 指向 `127.0.0.1:7890`，但该代理不可用。Bender/GitHub 下载需要临时绕开代理和全局 gitconfig：

   ```bash
   cd external_repos/ara/hardware
   env HTTP_PROXY= HTTPS_PROXY= http_proxy= https_proxy= ALL_PROXY= all_proxy= GIT_CONFIG_GLOBAL=/dev/null make checkout
   make apply-patches
   ```

5. 尝试 Verilator：
   - `make verilate config=2_lanes`
   - `app=hello_world make simv config=2_lanes`

   当前状态：已完成，`hello_world` RTL 仿真通过。

   Debian `verilator` 包在 Ara 的 hierarchical Verilator flow 中会寻找 `/usr/share/verilator/verilator_bin`，但实际二进制在 `/usr/bin/verilator_bin`。当前使用临时 `VERILATOR_ROOT` workaround：

   ```bash
   mkdir -p /tmp/verilator-root
   ln -sfn /usr/share/verilator/bin /tmp/verilator-root/bin
   ln -sfn /usr/share/verilator/include /tmp/verilator-root/include
   ln -sfn /usr/share/verilator/examples /tmp/verilator-root/examples
   ln -sfn /usr/bin/verilator_bin /tmp/verilator-root/verilator_bin

   cd external_repos/ara/hardware
   VERILATOR_ROOT=/tmp/verilator-root make verilate config=2_lanes veril_path=/usr/bin
   VERILATOR_ROOT=/tmp/verilator-root app=hello_world make simv config=2_lanes veril_path=/usr/bin
   ```

   成功产物：

   - `external_repos/ara/hardware/build/verilator/Vara_tb_verilator`
   - `external_repos/ara/apps/bin/hello_world`

   `hello_world` 仿真输出包含：

   ```text
   Ariane says Hello!
   Core Test *** SUCCESS *** (tohost = 0)
   Executed cycles:  4e8
   Simulation speed: 2579.06 cycles/s
   ```

   官方 dotproduct benchmark 也已验证：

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

   得到 `[hw-cycles]`：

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

   计数口径见：

   `hardware_baseline/ARA2_CYCLE_COUNTING_METHOD.md`

6. 成功后写第一份报告：
   - 当前状态：已完成。
   - 已有 `hello_world` baseline、`dotproduct` RVV baseline、cycle counting method 三份记录。

## 10. 和后续 FHE microkernel 的关系

Ara2 bring-up 成功后，才开始考虑移植 FHE-like microkernel：

| FHE-like kernel | 目的 |
|---|---|
| Barrett multiply | lane ALU/multiplier baseline |
| Automorphism row permutation | SLDU/permutation + VLSU baseline |
| Strided/indexed load/store | VLSU/address generation baseline |
| NTT butterfly | arithmetic + memory layout baseline |

这些 microkernel 的设计可以参考已有软件代码，但必须适配 Ara bare-metal app flow，而不是直接搬 OpenFHE。
