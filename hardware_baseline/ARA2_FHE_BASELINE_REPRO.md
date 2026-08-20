# Ara2 FHE 微核基线复现实录

本文档只讲一件事：**怎么在当前仓库里，一步步复现我已经跑过的 Ara2 + VLEN=512 的 FHE 微核 baseline**。

不讲研究判断，不讲后续 ISA 扩展，只讲：

1. 依赖和环境是什么  
2. 每一步命令怎么敲  
3. 每个结果文件在哪里  
4. 哪些坑我已经踩过

---

## 1. 当前基线对象

当前已经落地并跑过的微核有：

1. `fhe_barrett`
   - 路径：`external_repos/ara/apps/fhe_barrett`
   - 含义：RVV Barrett modmul baseline

2. `fhe_ntt_bfly`
   - 路径：`external_repos/ara/apps/fhe_ntt_bfly`
   - 含义：NTT butterfly + Shoup twiddle mul baseline

3. `fhe_auto_precomp`
   - 路径：`external_repos/ara/apps/fhe_auto_precomp`
   - 含义：precompute-based automorphism / permutation baseline

4. `fhe_auto_2d`
   - 路径：`external_repos/ara/apps/fhe_auto_2d`
   - 含义：2D HFAuto 风格 automorphism baseline
   - 注意：这条线我在中途暂停前，**代码已经建好并重新编译过，但还没完成最后一次干净仿真确认**

---

## 2. 基本前提

### 2.1 工作目录

仓库根目录：

```bash
cd /home/derleere/NTT-RVV-project
```

### 2.2 Ara 配置

我当前统一使用的是：

- `2 lanes`
- `VLEN=512`

配置文件是：

[`external_repos/ara/config/2_lanes_512.mk`](/home/derleere/NTT-RVV-project/external_repos/ara/config/2_lanes_512.mk)

内容很简单：

```makefile
nr_lanes ?= 2
vlen ?= 512
```

### 2.3 Python 环境

Ara 自带一些 `gen_data.py` 脚本依赖 `numpy`。我没有改 Ara 官方脚本去绕过它，而是单独建了一个虚拟环境：

```bash
cd /home/derleere/NTT-RVV-project
python3 -m venv .venv-ara
. .venv-ara/bin/activate
pip install numpy
deactivate
```

后续命令里统一用：

```bash
PYTHON=/home/derleere/NTT-RVV-project/.venv-ara/bin/python
```

### 2.4 编译器路径

Ara 默认想找它自己安装的 `install/riscv-llvm/bin/clang`，但本机没有完整走那套。

我实际用的是 **系统 clang + riscv sysroot override**：

```bash
RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu'
RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump
RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip
```

这是当前能跑通 app 编译的关键。

### 2.5 Verilator

你之前已经确认本机有：

- `verilator`
- `verilator_bin`
- `ninja`
- `flex`
- `bison`

我当前用的是：

```bash
VERILATOR_ROOT=/tmp/verilator-root
veril_path=/usr/bin
```

如果 `/tmp/verilator-root` 丢了，需要重建这几个符号链接：

```bash
mkdir -p /tmp/verilator-root
ln -snf /usr/share/verilator/bin /tmp/verilator-root/bin
ln -snf /usr/share/verilator/include /tmp/verilator-root/include
ln -snf /usr/share/verilator/examples /tmp/verilator-root/examples
ln -snf /usr/bin/verilator_bin /tmp/verilator-root/verilator_bin
```

---

## 3. 总体跑法

我当前的复现流程固定成两步：

1. **先编译 app ELF**
   - 在 `external_repos/ara/apps`
   - 这一步会顺带跑对应 app 的 `script/gen_data.py`

2. **再单独跑 RTL 仿真**
   - 在 `external_repos/ara/hardware`
   - 读取 `apps/bin/<app>` 这个 ELF

这个顺序必须分开看。原因很简单：

- 如果你一边重编 app，一边马上起仿真，仿真可能会吃到**旧 ELF**
- 我中间就踩过这个坑，尤其是 `fhe_ntt_bfly` 和 `fhe_auto_2d`

所以最稳妥的做法是：

1. 先把 `make bin/<app>` 跑完
2. 确认退出成功
3. 再单独跑 `make simv`

---

## 4. 通用命令模板

### 4.1 编译模板

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/apps

make bin/<app_name> config=2_lanes_512 \
  PYTHON=/home/derleere/NTT-RVV-project/.venv-ara/bin/python \
  RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu' \
  RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump \
  RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip
```

如果 app 需要自定义输入参数，就加：

```bash
def_args_<app_name>='...'
```

例如：

```bash
def_args_fhe_auto_precomp='4096 257'
```

### 4.2 仿真模板

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/hardware

VERILATOR_ROOT=/tmp/verilator-root \
app=<app_name> \
make simv config=2_lanes_512 veril_path=/usr/bin
```

### 4.3 输出怎么看

真正要看的通常是这三行：

```text
[scalar-sw-cycles]: ...
[sw-cycles]: ...
[hw-cycles]: ...
```

解释：

- `scalar-sw-cycles`
  - 我手写加进去的标量参考路径周期
  - 用来和 RVV 算 speedup

- `sw-cycles`
  - app 内部 `rdcycle` 读出来的向量 kernel 周期

- `hw-cycles`
  - Ara testbench 统计的硬件侧窗口周期
  - 这是硬件 baseline 里更应该引用的数字

---

## 5. 已跑通微核的复现命令

### 5.1 Barrett

#### 编译

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/apps

make bin/fhe_barrett config=2_lanes_512 \
  PYTHON=/home/derleere/NTT-RVV-project/.venv-ara/bin/python \
  RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu' \
  RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump \
  RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip
```

#### 仿真

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/hardware

VERILATOR_ROOT=/tmp/verilator-root \
app=fhe_barrett \
make simv config=2_lanes_512 veril_path=/usr/bin
```

#### 我拿到的结果

`N=4096`

```text
[scalar-sw-cycles]: 588915
[sw-cycles]: 83548
[hw-cycles]: 83457
```

另外我还跑过 `N=1024`，方法是给 app 传默认参数覆盖：

#### 编译（1024）

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/apps

make bin/fhe_barrett config=2_lanes_512 \
  def_args_fhe_barrett=1024 \
  PYTHON=/home/derleere/NTT-RVV-project/.venv-ara/bin/python \
  RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu' \
  RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump \
  RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip
```

#### 结果（1024）

```text
[scalar-sw-cycles]: 146568
[sw-cycles]: 20962
[hw-cycles]: 20871
```

---

### 5.2 NTT butterfly

#### 编译

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/apps

make bin/fhe_ntt_bfly config=2_lanes_512 \
  PYTHON=/home/derleere/NTT-RVV-project/.venv-ara/bin/python \
  RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu' \
  RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump \
  RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip
```

#### 仿真

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/hardware

VERILATOR_ROOT=/tmp/verilator-root \
app=fhe_ntt_bfly \
make simv config=2_lanes_512 veril_path=/usr/bin
```

#### 我拿到的结果

`pairs=4096`

```text
[scalar-sw-cycles]: 256339
[sw-cycles]: 83516
[hw-cycles]: 83467
```

---

### 5.3 automorph precomp

这个 app 吃两个参数：

1. `N`
2. `k`

我目前跑的是 `4096 257`。

#### 编译

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/apps

make bin/fhe_auto_precomp config=2_lanes_512 \
  def_args_fhe_auto_precomp='4096 257' \
  PYTHON=/home/derleere/NTT-RVV-project/.venv-ara/bin/python \
  RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu' \
  RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump \
  RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip
```

#### 仿真

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/hardware

VERILATOR_ROOT=/tmp/verilator-root \
app=fhe_auto_precomp \
make simv config=2_lanes_512 veril_path=/usr/bin
```

#### 我拿到的结果

`N=4096, k=257`

```text
[scalar-sw-cycles]: 100455
[sw-cycles]: 26694
[hw-cycles]: 26635
```

这个结果目前是最重要的，因为它对应的是**当前更接近 OpenFHE 真正集成路径**的 permutation baseline。

---

## 6. `fhe_auto_2d` 当前状态

### 6.1 我想测什么

`fhe_auto_2d` 不是当前最优实际路径，而是更接近你说的那个方向：

- 当前可能不如 `precomp`
- 但后面如果有 ISA / µarch 支持，也许会更有说法

也就是：它更偏“扩展后潜力路径”的 baseline。

### 6.2 编译命令

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/apps

make bin/fhe_auto_2d config=2_lanes_512 \
  def_args_fhe_auto_2d='4096 257' \
  PYTHON=/home/derleere/NTT-RVV-project/.venv-ara/bin/python \
  RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu' \
  RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump \
  RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip
```

### 6.3 仿真命令

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/hardware

VERILATOR_ROOT=/tmp/verilator-root \
app=fhe_auto_2d \
make simv config=2_lanes_512 veril_path=/usr/bin
```

### 6.4 当前暂停点

这条线我在中途暂停前做了两件事：

1. 已经把 app 建好了
2. 已经把 `malloc` 去掉，改成了 `N<=4096` 的静态工作区

文件在：

- [main.c](/home/derleere/NTT-RVV-project/external_repos/ara/apps/fhe_auto_2d/main.c)
- [kernel/auto_2d.c](/home/derleere/NTT-RVV-project/external_repos/ara/apps/fhe_auto_2d/kernel/auto_2d.c)
- [script/gen_data.py](/home/derleere/NTT-RVV-project/external_repos/ara/apps/fhe_auto_2d/script/gen_data.py)

但我**还没完成最后一次干净仿真确认**，因为你在那一步把任务暂停了。

所以现在它的状态是：

- **代码已更新**
- **已重新编译**
- **结果未最终确认**

如果你要继续这条线，最正确的下一步就是**只跑一次干净仿真**：

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/hardware

VERILATOR_ROOT=/tmp/verilator-root \
app=fhe_auto_2d \
make simv config=2_lanes_512 veril_path=/usr/bin
```

---

## 7. 为什么我这么跑

### 7.1 不直接接 `benchmark.sh`

Ara 官方 `scripts/benchmark.sh` 是能用的，我前面已经验证过 `dotproduct`。

但它的问题是：

1. 会大规模 `clean`
2. 每个点都重编很多无关 kernel
3. 输出很吵
4. 不适合我们这种“快速插入 FHE 自定义微核、逐个看数值”的工作方式

所以我这里采用的是：

- **Ara 原生 app 结构**
- **自定义 FHE 微核**
- **Ara 原生 RTL 仿真入口**

这条线更短，也更适合当前阶段。

### 7.2 为什么 app 里同时放 scalar 和 RVV

因为现在还在 baseline 阶段，我需要两个东西：

1. correctness oracle
2. 一个最基本的 speedup 量级判断

所以我在每个 app 里都保留了：

- scalar 参考路径
- RVV 路径

这样每次仿真结束都能同时拿到：

- `scalar-sw-cycles`
- `sw-cycles`
- `hw-cycles`

### 7.3 为什么很多点统一用 `N=4096`

因为这和你当前 FHE 工作最容易接上。

现在我们要建立的是：

- **ISA 扩展前**
- **和现有软件实现相连**
- **能作为硬件 baseline 的数据**

所以我优先把 `4096` 这个点打通，而不是先追求很花的 sweep。

---

## 8. 我踩过的坑

### 8.1 旧 ELF 被仿真吃进去

这是最大坑。

如果你一边 `make bin/...`，一边立刻 `make simv`，仿真可能读到旧的 `apps/bin/<app>`。

**规避方法**：

1. 先跑完整编译
2. 确认编译退出成功
3. 再单独起仿真

### 8.2 Ara 默认 LLVM 路径不存在

Ara 默认会找：

```text
external_repos/ara/install/riscv-llvm/bin/clang
```

本机没有这套，所以必须传：

```bash
RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu'
```

### 8.3 `numpy` 不在系统 `python3`

很多 `gen_data.py` 脚本需要 `numpy`。

我没有往系统 Python 里装，而是单独用了：

```text
/home/derleere/NTT-RVV-project/.venv-ara/bin/python
```

### 8.4 `fhe_auto_2d` 的动态分配

我第一次写 `fhe_auto_2d` 时用了 `malloc`，在 Ara bare-metal 环境里不稳。

后来改成了静态数组：

- 最大支持 `N=4096`
- 当前够用

---

## 9. 如果你要自己从零重跑一遍

最短路径如下。

### 9.1 先验证环境

```bash
verilator --version
ninja --version
flex --version
bison --version
```

### 9.2 准备 Python

```bash
cd /home/derleere/NTT-RVV-project
python3 -m venv .venv-ara
. .venv-ara/bin/activate
pip install numpy
deactivate
```

### 9.3 确认 Verilator root

```bash
mkdir -p /tmp/verilator-root
ln -snf /usr/share/verilator/bin /tmp/verilator-root/bin
ln -snf /usr/share/verilator/include /tmp/verilator-root/include
ln -snf /usr/share/verilator/examples /tmp/verilator-root/examples
ln -snf /usr/bin/verilator_bin /tmp/verilator-root/verilator_bin
```

### 9.4 跑一个最稳的例子：`fhe_barrett`

#### 编译

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/apps

make bin/fhe_barrett config=2_lanes_512 \
  PYTHON=/home/derleere/NTT-RVV-project/.venv-ara/bin/python \
  RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu' \
  RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump \
  RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip
```

#### 仿真

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/hardware

VERILATOR_ROOT=/tmp/verilator-root \
app=fhe_barrett \
make simv config=2_lanes_512 veril_path=/usr/bin
```

如果这一步过了，说明整条 Ara + 512-bit + 自定义 FHE 微核流程是通的。

---

## 10. 当前最值得记的结果

到你暂停为止，我已经确认的结果是：

### `fhe_barrett`

`N=4096`

```text
scalar-sw = 588915
vector-sw = 83548
hw       = 83457
```

### `fhe_ntt_bfly`

`pairs=4096`

```text
scalar-sw = 256339
vector-sw = 83516
hw       = 83467
```

### `fhe_auto_precomp`

`N=4096, k=257`

```text
scalar-sw = 100455
vector-sw = 26694
hw       = 26635
```

### `fhe_auto_2d`

```text
尚未完成最终干净确认
```

---

如果你要，我下一步可以把这个文档再压缩成一个“只保留命令、不保留解释”的 cheat sheet。  
