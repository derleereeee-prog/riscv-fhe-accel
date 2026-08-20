# gem5 与 Ara speedup gap：memory 模块拆解

## 目录

1. [总问题的拆解口径](#总问题的拆解口径)
2. [第 1 次：unit-stride load/store](#第-1-次unit-stride-loadstore)
3. [第 2 次：indexed load / gather](#第-2-次indexed-load--gather)
4. [第 3 次：scratch state spill](#第-3-次scratch-state-spill)
5. [第 4 次：ModDown 复合链](#第-4-次moddown-复合链)
6. [第 5 次：完整 NTT 的 stage/layout](#第-5-次完整-ntt-的-stagelayout)
7. [阶段性结论与行动方案](#阶段性结论与行动方案)

## 总问题的拆解口径

compute 已经有对照：`fhe_barrett` 在 Ara 上 7.06x、gem5 上 6.57x。两边 RVV 的绝对 cycles 相差约 4.5 倍，但 speedup 接近。因此当前要查的不是“gem5 为什么整体更快”，而是：

```text
哪些 memory 子模块让 scalar -> RVV 的收益在 Ara 上下降，而 gem5 没有同样下降？
```

每个模块只看三件事：

1. kernel 实际产生什么数据流；
2. Ara 的 speedup 数字说明哪个路径在消耗周期；
3. gem5 哪个具体参数没有表达该路径。

## 第 1 次：unit-stride load/store

### 测试和数据流

测试：`fhe_copy_layout`，Ara 配置 `2_lanes_512`，N=4096，`sizePart=3`，`sizeComp=5`。

RVV 核心循环只有：

```text
vsetvl
vle64(src)
vse64(dst)
```

共复制 8 个数组、32768 个 uint64：

```text
load  = 32768 * 8 B = 256 KiB
store = 32768 * 8 B = 256 KiB
```

这里没有乘法、加法或 reduction。因此这个测试测到的不是 compute FU，而是连续向量访存路径。

### Ara 数字的含义

| 项目 | 数值 |
|---|---:|
| scalar cycles | 319835 |
| RVV hw-cycles | 104539 |
| speedup | 3.06x |
| RVV cycles / copied uint64 | 3.19 |
| RVV 有效数据吞吐 | 约 5.02 B/cycle |

3.06x 的含义是：RVV 已经把标量逐元素 load/store 合并成向量访存，但没有消除数据搬运本身。每个 uint64 仍然必须从内存读一次、向内存写一次，所以它不可能得到 Barrett 那种 7x 的算术收益。

这个数字还说明 Ara 的 unit-stride VLSU 不是完全失效：它确实提供了约 3 倍收益。剩下的 104539 cycles 是连续数据经过 VLSU、AXI、VRF 和 store 提交路径的成本，而不是 scalar 循环控制成本。

### Ara 实际经过的路径

Ara 的 `vle64` 不是一个在 FU 表中记一个 latency 的操作。根据 `vldu`/`vstu` 结构，路径至少包含：

```text
地址生成
-> AXI burst/read 或 write
-> beat 对齐和数据切片
-> natural memory layout 与 lane organization 之间的 shuffle
-> 每 lane 的 result/operand queue
-> VRF grant / commit
```

load 的结果只有在 VRF 最终 grant 后才提交；store 则要从 lane 取 operand，组 AXI beat，等待 AXI write response。因而“连续地址”只消除了地址计算的复杂性，没有消除 AXI beat、lane 映射和 VRF 提交成本。

### gem5 对应的参数

gem5 对同一段 RVV 代码的处理是：

```text
SimdUnitStrideLoad/Store
-> CustomSIMDLdSt
-> CPU dcache
-> L1/L2/L3 timing model
```

相关配置是：

```text
CustomSIMDLdSt.count = 8
L1D = 64 KiB, 4-way, 2-cycle data/response timing
L2 = 1 MiB, 16-way, 5-cycle timing
L3 = 32 MiB, 16-way, 20-cycle timing
cache line = 128 B
L1 stride prefetcher
```

问题不在于 `count=8` 单独代表了“每周期传 8 个元素”。它代表最多 8 个 SIMD load/store 可以作为抽象 FU 资源被调度；真正的 memory timing 还由 cache 和 O3 load queue 决定。关键是这个模型没有 Ara 的以下阶段：

```text
AXI beat 到 VRF 的 shuffle/deshuffle
VLSU result queue 的 grant/commit
lane/VRF 端口冲突
Ara VLSU 与 CVA6/Ara L2 的连接方式
```

因此 gem5 的连续访存成本主要表现为 cache line 请求和 cache latency；Ara 的成本还包括“把内存顺序的数据转换成 lane/VRF 顺序并提交”。这些成本在 scalar 和 RVV 中的缩放方式不同，才会改变 speedup。

### 一个容易被忽略的结构差异

Ara 文档明确说明：Ara 自己的 LSU 直接连接 L2 memory，绕过 CVA6 的 L1 data cache。gem5 的 vector load/store 则挂在 `system.cpu.dcache` 上，先经过 64 KiB L1D。

这意味着两边即使都使用“连续访问”，cache 层次也不是同一个东西：

```text
gem5: RVV load/store -> CPU L1D -> L2 -> L3 -> DRAM
Ara:  RVV VLSU       -> Ara AXI -> Ara L2 SRAM
```

这个差异会同时影响 scalar 和 RVV，但影响方式不同：scalar 是大量独立的 8B 访问，RVV 是 VLSU 组织的 burst/beat 访问。不能只用 gem5 的 L1 hit latency 去推断 Ara 的 VLSU 周期。

### 对总问题的结论

`fhe_copy_layout` 证明的是：

```text
连续访存本身已经能让 Ara RVV 得到约 3x；
但 Ara 的真实 VLSU/AXI/VRF 路径把收益限制在约 3x，而不是 compute 的约 7x。
```

所以 unit-stride memory 可以解释一部分 speedup 差距，但它不是最严重的模块。它没有复杂地址，也没有 gather；如果更复杂的模块只有 1.5x 或 2x，差距必须来自额外的状态读写、indexed/strided 请求组织或不可重叠的 VRF/VLSU 依赖，不能继续归因于普通连续 load/store。

## 第 2 次：indexed load / gather

### 测试和数据流

测试：`fhe_auto_precomp`，N=4096，`k=257`。

RVV 核心循环是：

```text
vle32(precomp)
-> vzext
-> vsll 3
-> vloxei64(src, offset)
-> vse64(dst)
```

每个元素包含：

```text
4 B 连续 index load
8 B indexed source load
8 B 连续 store
```

显式数据量约 20 B/element。算术只有 zero-extend 和左移，因而它可以作为“indexed memory 相对 unit-stride 多出了什么”的对照，而不是 compute 测试。

### Ara 数字与 unit-stride 对照

| 模式 | scalar cycles | RVV hw-cycles | speedup | RVV 单元素成本 |
|---|---:|---:|---:|---:|
| copy layout | 319835 | 104539 | 3.06x | 3.19 cyc/uint64 |
| indexed gather | 100455 | 26635 | 3.77x | 6.50 cyc/element |

indexed 的 speedup 是 3.77x，看起来高于 copy 的 3.06x，但这不是 indexed 更快。它的 scalar 基线更差：scalar 需要逐元素读取 index、计算地址、再读取 source；所以分母变大，比例反而更高。

看 RVV 的绝对单位成本，indexed 是 6.50 cycles/element，而 copy 是 3.19 cycles/uint64，约 2.04 倍。按显式搬运量算，indexed 约 3.08 B/cycle，copy 约 5.02 B/cycle。真正的结论是：

```text
RVV 能同时隐藏一部分 indexed scalar 地址计算，所以 speedup 仍有 3.77x；
但 Ara 的 indexed memory 吞吐只有 unit-stride 的约 61%。
```

### Ara 中增加的具体成本

Ara 的 `addrgen` 对 unit-stride 和 indexed 走不同路径：

```text
unit-stride:
  连续地址 -> AXI burst

indexed:
  从 VRF 取 index operand
  -> deshuffle index
  -> 计算一个 indexed 地址
  -> 生成一个 AXI 请求
  -> 检查/推进下一个 index
```

Ara 文档对 indexed 路径的描述直接指出两点：indexed 访问会降低总线利用率，并且会让前端一直等到最后一个元素完成检查；此外，索引源操作数还要在 `addrgen` 中 deshuffle。

这解释了 6.50 cycles/element 与 copy 3.19 的差异。多出的周期不是 `vsll`，而是：

```text
索引向量从 VRF 到 addrgen 的传递
逐元素地址请求组织
indexed 请求不能像 unit-stride 那样合并成连续 burst
请求返回后写回 VRF 的流程
```

因此 indexed memory 的瓶颈比 unit-stride 更靠近 VLSU/addrgen/AXI，而不是 cache latency 本身。即使 `src` 约 32 KiB、可能命中近端存储，也不会消除这些请求组织成本。

### gem5 没有表达什么

gem5 的 `func_units.py` 把 `SimdUnitStrideLoad`、`SimdIndexedLoad` 等都放进同一个 `CustomSIMDLdSt` 描述，并默认给这个 FU `count=8`。这只区分 op class，不区分两种访问在 Ara 中完全不同的请求生成路径。

gem5 仍然会经过 cache timing，但它没有为 indexed op 单独表达：

```text
每个 index 的 addrgen FSM 周期
index operand deshuffle
indexed 请求导致的 AXI 利用率下降
前端等待最后一个 indexed 元素
```

所以 gem5 对 indexed kernel 的乐观之处不是简单的“cache 更大”，而是把 indexed load 作为一个可由抽象 SIMD LSU 调度的操作；Ara 则把它拆成连续的地址生成和 AXI 请求序列。

### 与第一个模块合并后的结论

前两个模块已经能区分两种 memory 成本：

| memory 类型 | Ara RVV 成本 | Ara speedup | 限制来源 |
|---|---:|---:|---|
| unit-stride | 3.19 cyc/uint64 | 3.06x | burst、AXI、VRF、提交 |
| indexed | 6.50 cyc/element | 3.77x | addrgen、逐请求组织、deshuffle、AXI 利用率 |

因此，不能把所有 memory 都归结为“访存带宽不够”。更准确的层次是：

```text
连续访存：数据搬运本身限制 speedup；
indexed 访存：地址和请求组织额外限制单位吞吐；
```

这也给总任务一个可直接使用的判别标准：任务中如果只是连续 load/store，gem5/Ara 的差异应接近 unit-stride 这一层；如果包含 `vloxei*`、strided 或类似 permutation 的 memory access，就要额外计入 addrgen 和请求组织差异。不能拿 copy 的 speedup 去外推这类任务。

## 第 3 次：scratch state spill

### 测试和数据流

测试：`fhe_signed_decomp_direct`，N=1024，`digitsG2=4`，`reps=16`。

这个 kernel 沿 N 维度向量化，但 digit 维度存在循环依赖：下一轮 digit 使用上一轮更新后的 `d0/d1`。

scalar 可以在处理一个 coefficient 时把状态留在标量寄存器：

```text
d0/d1 in registers
-> 连续处理多个 digit
-> 写 output
```

RVV 版本按 N 个 coefficient 并行，因此把状态放进数组：

```text
load scratch0/scratch1
-> shift / subtract / update
-> store scratch0/scratch1
-> load output
-> add digit
-> store output
```

`scratch0/scratch1` 不是算法输入输出本来就需要的流量，而是当前 RVV 数据布局为保存跨 digit 状态主动引入的流量。这是该模块和前两个 memory 模块的根本区别。

### Ara 数字

| 项目 | 数值 |
|---|---:|
| scalar cycles | 1830980 |
| RVV hw-cycles | 1243144 |
| speedup | 1.47x |
| RVV cycles / digit-element | 18.97 |

对照：Barrett 是 7.06x、20.38 cycles/element；unit-stride copy 是 3.06x、3.19 cycles/uint64。Signed decomposition 的 RVV 单位成本接近 Barrett，但 speedup 只有 1.47x，说明它的高周期并不是单纯由 shift/ALU latency 造成，而是 scalar 和 RVV 的 memory/state 流量已经不对称。

### Ara 微架构对应关系

Ara 的 VRF 由每 lane 的单端口 bank 组成，operand requester 负责跨功能单元仲裁；sequencer 的依赖机制还会按元素限制存在 RAW/WAR/WAW 依赖的 operand fetch。对于这个 kernel，影响不是某一个参数，而是下面这条链：

```text
scratch load
-> VRF 写入
-> shift/mask/ALU
-> VRF 读出
-> scratch store
-> 下一 digit 再 load
```

状态的 load/store 不能像独立 streaming copy 那样简单合并掉，因为下一 digit 必须等到上一 digit 的 `d` 更新完成。于是 unit-stride VLSU 的连续访问能力仍然存在，但被 digit 之间的依赖限制了；VRF 的读写仲裁和 store 提交也不能被完全隐藏。

因此 1.47x 的含义是：

```text
算术部分已经向量化；
但向量化引入的状态搬运和跨 digit 依赖吞掉了大部分收益。
```

这比“Ara 的 shift 比 gem5 慢”更准确。现有代码和 Ara 微架构可以直接支持这个归因方向，但仅凭总 cycle 还不能把剩余周期精确分成 VRF、VLSU 和 dependency stall 三部分。

### gem5 为什么会低估它

gem5 的模型把 scratch load/store 看成普通 SIMD memory op，且有：

```text
64 KiB L1D
大 LQ/SQ、ROB、IQ
O3 load/compute overlap
抽象 vector register rename
```

它没有显式表达 Ara 的单端口 VRF bank、operand requester 仲裁和逐元素 chaining credit。因此 gem5 可以把一部分 scratch load、shift 和 output update 重叠起来，而 Ara 必须按真实 ready/grant/依赖关系推进。

这里的差异不是 indexed 地址生成差异。`fhe_signed_decomp_direct` 只使用 unit-stride load/store；它在 1.47x 的低 speedup 说明，即使地址规整，只要 memory 是“循环状态 spill”，也可能比普通 streaming memory 严重得多。

### 与前两个模块合并后的结论

| 类型 | 代表测试 | Ara speedup | memory 的角色 |
|---|---|---:|---|
| streaming unit-stride | `fhe_copy_layout` | 3.06x | 算法必需的数据搬运 |
| indexed/gather | `fhe_auto_precomp` | 3.77x | 地址生成和请求组织额外受限 |
| state spill | `fhe_signed_decomp_direct` | 1.47x | RVV 为保存依赖状态新增的读写 |

因此当前 memory 侧已经不能只用“带宽”一个概念解释。至少有三种不同瓶颈：

```text
数据流量本身
地址/请求组织
状态保存和不可重叠依赖
```

其中第三类最能解释为什么某些任务的 speedup 会掉到 2x 以下：它不仅没有减少 scalar 原本的 memory 工作，RVV 还额外制造了 scratch traffic。

## 第 4 次：ModDown 复合链

这个模块不能简单归类成“memory-bound”或“compute-bound”。测试 `fhe_moddown_step` 在每个 coefficient 上做的是：

```text
load src, switched
-> diff = src - switched，并处理 borrow
-> vector-scalar Barrett reduction
-> store out
```

RVV 版本里，单个元素除了两次 load 和一次 store，还要经过：

```text
vsub, vadd, vmsltu, vmerge
3 次 vmul/vmulhu 组合
多次 shift/or 估商
两次 conditional subtract
```

Ara 结果是：

```text
scalar = 1,497,733
RVV    =   753,307
speedup = 1.99x
```

而纯 `fhe_barrett` 是 7.06x。这个落差本身就是最重要的数据：Barrett 的算术并行收益，在 ModDown 中被输入差分、borrow correction、额外 load/store 和 reduction 前后的依赖链消耗掉了。不能用“Barrett 7x，所以 ModDown 也应接近 7x”去估算真实 keyswitch。

这里还有一个比单个模块更有用的合并判断：

```text
copy 的限制：必须搬运数据；
indexed 的限制：地址和请求组织；
signed decomposition 的限制：状态 spill；
ModDown 的限制：memory 与长算术链相互等待。
```

因此 ModDown 是前面几类成本的第一次组合，而不是第四种完全独立的 memory 类型。它说明总 workload 的低 speedup 很可能不是由一个巨大 memory bottleneck 造成，而是多个不能完全重叠的阶段串在一起。

### 与 NTT butterfly 的对照：把 ModDown 的周期拆开

`fhe_ntt_bfly` 提供了一个更干净的对照。它每个 pair 有：

```text
4 次 64-bit load：u, v, w, wp
2 次 64-bit store：out0, out1
```

显式搬运量是 48 B/pair，Ara RVV 成本约 20.4 cycles/pair。

`fhe_moddown_step` 每个 coefficient 只有：

```text
2 次 64-bit load：src, switched
1 次 64-bit store：out
```

显式搬运量是 24 B/element，但 Ara RVV 成本却是 26.27 cycles/element。

这个反差排除了一个过于简单的解释：ModDown 的低 speedup 不是因为它搬的数据比 NTT butterfly 多。它的数据流量只有 NTT butterfly 的一半，周期反而更高。

真正的区别在算术依赖链：

```text
NTT butterfly:
  vmulhu(v, wp)
  vmul(v, w)
  vmul(qhat, q)
  wv correction
  u + wv / u - wv

ModDown:
  diff correction
  vmulhu(diff, pinv) + vmul(diff, pinv)
  x1 = shift/or
  vmulhu(x1, mu) + vmul(x1, mu)
  q_est = shift/or
  vmul(q_est, q)
  两次 conditional subtract
```

ModDown 有两级乘法/估商过程，NTT butterfly 只有一级 Shoup reduction。ModDown 后一级使用前一级的 `x1/q_est`，所以这些指令不能被 Ara 的两条 lane 当作独立操作并行推进。这个链条解释了为什么 ModDown 的 RVV 单位成本高于 NTT，即使它的 memory traffic 更少。

### Ara RTL 中对应的限制

在 Ara lane 中，VALU 不是把一整条向量作为一个可无限重命名的 gem5 SIMD 指令流来执行。每条 vector instruction 的元素会经过 operand queue，从 VRF 取操作数，结果进入小的 result queue，再由 VRF grant/commit 写回；有依赖时，operand requester 按前一条指令的结果写入速率放行后继元素。

对 ModDown 来说，关键依赖是：

```text
diff -> x1 -> q_est -> res -> correction
```

因此每个向量元素都必须沿这条链经过 Ara 的 VALU/VRF 流程。`issueWidth` 或较大的 ROB 不能把同一个元素的后继依赖消掉；它只能重叠不同指令或不同未完成访存。

gem5 的 `SimdMult=5`、`SimdShift=3` 等参数给每个 op 一个抽象 latency，并由 O3 调度尝试重叠独立指令。它没有把 Ara 的“结果写回 VRF 后，依赖元素何时获得 operand credit”作为同等具体的限制。因此 gem5 可能正确表示操作数量，却低估这条多阶段 reduction 链在 Ara 上的逐元素推进成本。

### 对 ModDown 结论的修正

现在可以把之前的笼统结论改成更具体的两部分：

1. `2 load + 1 store` 让 ModDown 比纯 Barrett 多出 memory 和 correction 工作，但这不是它高周期的主证据；NTT 对照显示更少的数据也可以更慢。
2. 主要结构差异是 ModDown 有两级 vector-scalar Barrett 估商链，且中间结果串行依赖；这是 Ara 上 RVV 只有 1.99x、而 NTT butterfly 仍有 3.07x 的直接解释。

因此，ModDown 是一个“算术依赖链受 Ara 微架构限制、同时被普通访存摊薄”的模块，不应再称为单纯的 memory-bound 模块。它和前三个模块合并后，已经得到一个更可操作的判断：

```text
低 speedup 任务需要检查的不是总 memory bytes，
而是每个向量结果是否必须经过多次 VRF/VALU 往返后才能成为下一步的输入。
```

gem5 中这些操作分别落到抽象的 `SimdUnitStrideLoad/Store`、`SimdAlu`、`SimdMult` 和 `SimdShift`，并由 O3 的 issue、ROB、load queue 尝试重叠。Ara 则要让这些指令经过真实 lane、VRF operand fetch、VLSU 和依赖控制。由于这条 reduction 链本身有 RAW 依赖，O3 的宽度不能无限消除它；但 gem5 仍然没有表达 Ara 各阶段之间的具体 ready/grant 节奏。

所以这个测试对总任务的价值在于：它把“compute 参数造成绝对周期差”和“memory 参数改变 speedup 结构”连接起来了。纯 Barrett 中两边 speedup 接近；加入 ModDown 的外围数据流后，Ara speedup 下降到约 2x。EvalRotate 这类 workload 如果包含大量 ModDown/keyswitch 链，就不能按纯 compute 或普通连续访存的 speedup 外推。

## 第 5 次：完整 NTT 的 stage/layout

这里分析 `fhe_ntt_kl_pease` 的 N=256 smoke。它不是最终 NTT baseline，但已经保留了软件侧 KL/Pease 的真实 stage 结构，因此可以用来补 `ntt_bfly` 看不到的 layout 成本。

每个 butterfly 从当前 stage buffer 连续读两个向量，但结果使用 `vsse64`、stride=16 写回：

```text
vle64(U), vle64(V)
-> butterfly arithmetic
-> vsse64(result_0, stride=16)
-> vsse64(result_1, stride=16)
```

stride=16 对 e64 意味着相邻向量元素之间隔着一个 64-bit 槽位。两个结果是交错写回的，不是连续 store。每个 stage 完成后还交换 input/output buffer，下一 stage 再把整块结果读回来。

因此完整 NTT 的数据流是：

```text
每个 stage:
  读 N 个元素
  算 N/2 个 butterfly
  以 stride=16 写回 N 个元素
  交换两个 stage buffer
```

这和 `copy_layout` 不同：copy 只做一次连续搬运；NTT 对整组数据重复搬运多个 stage，而且每个 stage 的写回都不是 unit-stride。

N=256 的 Ara 结果是：

| 路径 | scalar | RVV | speedup |
|---|---:|---:|---:|
| forward KL | 56559 | 24222 | 2.33x |
| inverse Pease | 53270 | 25721 | 2.07x |

独立 butterfly 是 3.07x。这个差距不是简单的“完整 NTT 多了几条指令”，而是每个 stage 都重复支付非连续 store 和 buffer ping-pong。Ara 的 `addrgen` 对 unit-stride 可以形成 burst；对 strided access 则按 stride 推进地址、持续生成后续请求，不能获得同样的连续数据利用率。

KL 的前几个 stage 还用：

```text
vrgather(root_table, index)
vrgather(precomp_table, index)
```

这不是 `fhe_auto_precomp` 的 memory indexed load，而是 VRF/向量侧的 gather。Ara 中它经过 MASKU、lane operand path 和 VRF 交互；因此完整 NTT 同时包含两类 data movement：

```text
memory side: 反复的 vsse64 strided store 和 stage buffer 交换
VRF/global side: vrgather 的 index/data 传递
```

这也是为什么只看 gem5 的 `CustomSIMDLdSt` 不够：它最多抽象了 strided load/store 这个 op class，没有表示 Ara 中 strided request 的节奏，也没有表示 `vrgather` 的 MASKU/VRF 路径。

这个结果把已有模块进一步拼起来：

```text
copy layout:       连续流量限制，3.06x
auto precomp:      indexed addrgen/request，3.77x，但单位吞吐更差
signed decomp:     scratch state spill，1.47x
ModDown:           长算术依赖链 + 普通 load/store，1.99x
KL/Pease NTT:      strided store + buffer ping-pong + vrgather，约 2.1--2.3x
```

NTT 说明了一个重要边界：即使没有 scratch spill、没有 indexed memory load，只要算法反复进行 stage-level 非连续写回和重排，compute 的收益也不会直接传递到总 speedup。

所以当前总归因应从“gem5 memory 更强”收紧为：

> gem5 把不同 data-movement 形态都压缩成了可调度的 SIMD op；Ara 则分别为 burst、stride、VRF/MASKU 交互和 stage 间提交付费。任务中只要存在反复的 stage-level 重排，gem5 与 Ara 的 speedup 结构就会分开。

## 阶段性结论与行动方案

### 模块是否分析完

从“识别造成 speedup 结构差异的 workload 模块”这个层面，第一阶段已经完成。现在已经覆盖：

```text
连续 unit-stride 流量
indexed/gather 地址和请求组织
scratch state spill
memory + reduction 复合链
NTT stage 的 strided store / buffer ping-pong / vrgather
```

这些模块已经足够解释“为什么有些任务接近 compute speedup，而有些任务掉到 2x 甚至 1.5x”。但还没有完成另一件更细的事：把每个 Ara 模块的周期精确拆成 VLSU、VRF bank/operand requester、VALU、MASKU 和依赖等待。现有数据是 kernel 总周期，不能凭总周期伪造这种精度。

### 阶段性结论

当前可以确定的不是一句“memory 比 gem5 弱”，而是下面这条关系：

```text
compute-only:
  Ara/gem5 绝对 cycles 差约 4--5 倍，但 speedup 结构接近。

regular streaming:
  Ara unit-stride speedup 约 3x，数据搬运本身成为上限。

irregular movement:
  indexed、stride、vrgather 分别引入 addrgen、AXI、MASKU/VRF 成本。

stateful/compound:
  scratch spill 或多级 reduction 把这些成本与不可重叠依赖串起来，speedup 降到约 1.5--2.3x。
```

因此，总 workload 的 gem5/Ara gap 不是一个统一的 cache 参数差异，而是 gem5 的抽象方式把多种不同的 Ara 硬件路径折叠成了少数 SIMD op；当 workload 只包含规则算术时，这种折叠主要改变绝对周期；当 workload 包含数据重排、状态保存或长依赖链时，它会改变 scalar 到 RVV 的缩放关系。

### 下一步只做一个验证动作

最有信息量的验证是：对**同一个 KL/Pease NTT kernel**做 gem5 `simd_ldst` sensitivity，对比默认 `CustomSIMDLdSt.count=8` 和收紧到 1 的结果，必要时再加 `simd_fus=1` 作为第二个点。

原因是它同时包含：

```text
unit-stride load
strided store
vrgather
stage buffer ping-pong
```

而 Ara 已经有同算法 N=256 的结果。这个对照能直接回答：

```text
gem5 对 NTT 的乐观程度，主要来自抽象 SIMD load/store 资源，
还是来自 Ara 独有的 VLSU/VRF/MASKU/提交路径？
```

判定方式也很明确：

- 若 `simd_ldst=8 -> 1` 使 gem5 NTT 周期大幅上升，说明 strided memory 抽象确实是 gap 的主要可复现来源；
- 若变化很小，而 Ara 仍只有约 2x，则差距主要不在 gem5 的 `CustomSIMDLdSt.count`，而在 gem5 未建模的 VRF/MASKU/addrgen/依赖提交路径；
- `simd_fus=1` 只用于判断 compute FU 数量是否参与，不把它当成主要解释。

在这个 sensitivity 结果出来前，不继续增加新的 Ara workload。因为再列更多模块只会重复证明“复杂 workload 更慢”，不能区分 gem5 参数和 Ara RTL 路径。这个单一对照结果出来后，才决定是否需要进一步做 Ara RTL 波形/握手级分析，或者直接把当前结论收束成 gem5/Ara baseline 的适用边界。

### KL/Pease sensitivity 实测结果

实际运行的是 `ntt/bin/bench_ntt_ref`：同一个手写 scalar NTT/INTT 与同一个 RVV KL/Pease kernel，在 gem5 中只改变 `simd_ldst` 或 `simd_fus`。

| N | 配置 | NTT RVV | NTT speedup | INTT RVV | INTT speedup |
|---:|---|---:|---:|---:|---:|
| 1024 | default | 7001 | 14.91x | 6497 | 14.81x |
| 1024 | `simd_ldst=1` | 13490 | 7.74x | 11924 | 8.07x |
| 1024 | `simd_fus=1` | 11092 | 9.41x | 12682 | 7.59x |
| 4096 | default | 34191 | 15.10x | 29883 | 15.62x |
| 4096 | `simd_ldst=1` | 64328 | 8.02x | 56466 | 8.27x |
| 4096 | `simd_fus=1` | 52606 | 9.81x | 59287 | 7.88x |
| 16384 | default | 316470 | 7.36x | 286074 | 7.71x |
| 16384 | `simd_ldst=1` | 358543 | 6.50x | 326364 | 6.76x |
| 16384 | `simd_fus=1` | 338598 | 6.88x | 337828 | 6.53x |

### 结果解释

N=4096 是最清楚的区间：把 `simd_ldst` 从 8 收到 1，NTT RVV 周期增加 1.88 倍，speedup 从 15.10x 降到 8.02x；把 SIMD compute FU 从 2 收到 1，周期只增加 1.54 倍，speedup 降到 9.81x。

这直接证明两件事：

1. KL/Pease 的 gem5 speedup 对 vector memory 资源明显敏感，`simd_ldst=8` 确实放大了 strided-store NTT 的收益。
2. 把 `simd_ldst` 收到 1 后 gem5 仍有约 8x，而 Ara 同算法 N=256 只有约 2.1x。因此 `simd_ldst` 不是完整解释，Ara 仍有约 3--4 倍的 RVV 绝对周期没有被 gem5 表达。

`simd_fus=1` 的影响小于 `simd_ldst=1`，所以这个 kernel 的主要 gap 不在“gem5 有两条 SIMD compute FU”这一项。compute FU 数量会影响周期，但不是 speedup 分叉的主因。

N=16384 的结果还揭示了 cache/memory 层次：默认和 `simd_ldst=1` 的 NTT RVV 周期分别是 316470 和 358543，只差 1.13 倍，远小于 N=4096 的 1.88 倍；但默认 speedup 也已经从 15.10x 降到 7.36x。这表示工作集变大后，gem5 自己的 cache/memory timing 已经成为主要成本，单独减少抽象 SIMD LSU 数量的边际影响下降。

因此这次 sensitivity 把 gap 分成了三层：

```text
simd_ldst=8:
  能解释 N=4096 NTT gem5 speedup 的一大部分。

gem5 cache/O3 memory timing:
  影响 N=16384 的规模行为，但仍不是 Ara 的完整 VLSU/VRF 模型。

Ara-specific path:
  VLSU stride request、VRF/operand queue、MASKU/vrgather、result commit 和依赖节奏，
  解释为什么 gem5 收紧到 simd_ldst=1 后仍明显高于 Ara。
```

这比单纯说“gem5 memory 更强”更具体：`simd_ldst` 是已经被实验证明的一个参数，但它只负责 gap 的第一部分；剩余部分不能再靠调整 `simd_fus` 或 `simd_ldst` 两个数字解释。

## 下一阶段行动方案

不再增加新的 workload，按以下顺序收束现有证据：

1. 读取刚才三组 NTT sensitivity 的 `stats.txt`，对比 vector load/store 数量、L1/L2 miss、cache response 和 CPU committed cycles，确认 `simd_ldst=1` 的变慢究竟是 FU 排队、cache，还是 O3 重叠能力变化。
2. 如果统计显示 cache/prefetch 是主因，只做一个对应的 cache sensitivity；如果不是，停止继续调 gem5 cache 参数，把剩余 gap 归到 Ara 未建模的 VLSU/VRF/MASKU/commit 路径。
3. 用已经得到的 leaf/composite speedup 解释 workload：Barrett、copy、indexed、scratch、ModDown、NTT，映射到 MatVec/TFHE/EvalRotate 的整体结果，形成最终的“任务差异为何不同”结论。

这一步完成后，调研重点从“继续找模块”转为“确认 gem5 参数能解释多少、Ara RTL 路径还剩多少”，避免再做无法改变归因的测试。

## 对硬件工作的阶段性认识

### 问题不是简单的带宽不足

NTT sensitivity 的统计显示，gem5 L1D 有大量 miss，但 L2 data miss rate 只有约 0.16%--0.19%。因此当前 NTT 差距不能简单解释成 DRAM 或 L2 容量不足。

更有信息量的是访问形态：默认运行中约有 224 万条 `SimdStridedLoad` 和 58 万条 `SimdStridedStore`。把 `simd_ldst` 从 8 收到 1 后，周期增加约 1.9 倍，而 L2 data miss 仍然很低。

这说明硬件工作的重点不是“再加一个更大的 cache”或“把 memory bandwidth 做宽”，而是：

```text
非连续 vector access 如何生成请求；
多个请求如何保持并发；
数据如何从 memory layout 进入 VRF/lane layout；
store 结果如何重新组织并提交。
```

### 不应只设计更快的 modular multiplier

Barrett 纯 kernel 的 RVV speedup 约 7x，但 ModDown 只有约 2x，NTT KL/Pease 只有约 2.1--2.3x。单独缩短乘法/约减 latency，不会等比例传递到真实 workload。

ModDown 的关键链是：

```text
diff -> 两级估商/乘法 -> correction
```

如果扩展仍然把每个中间结果写回普通 VRF，再由下一条指令重新读取，那么只加速链条中的一个节点，VRF、operand 和依赖成本仍然存在。更值得关注的是能否减少中间结果往返、mask/correction 指令和阶段间等待。

### data movement 必须按形态设计

| 形态 | 主要成本 |
|---|---|
| unit-stride | 固定数据量和 VRF 提交 |
| indexed | addrgen、逐请求 AXI、index deshuffle |
| strided/stage layout | 非连续 store、交错写回、buffer ping-pong |
| scratch state | 跨迭代状态保存和依赖等待 |

因此一个通用的“更宽 LSU”未必能解决 NTT；一个通用 gather 也未必能解决 signed decomposition。硬件设计必须先确定要消除的是哪一种请求序列或中间状态。

### VRF 是共同汇合点

copy、indexed、NTT、ModDown、signed decomposition 最后都经过：

```text
VLSU / MASKU / VALU
-> operand queue
-> VRF bank arbitration
-> result queue
-> final grant / commit
```

这解释了为什么 gem5 只调整 `simd_ldst` 不能消除全部差距。后续硬件工作不能只看 VRF 容量，还要看：

```text
每周期 bank 读写数量；
VLSU、VALU、MASKU 同时访问时的冲突；
结果写回后后继指令何时获得 operand；
strided/gather 数据是否需要额外 shuffle/deshuffle。
```

### 软件布局和硬件扩展要分开判断

`signed_decomp_direct` 的 1.47x 部分来自当前 RVV 实现主动引入 scratch。这个成本未必是 Ara 对某条算术指令的固有惩罚，可能是沿 N 维度向量化后的状态布局选择。

所以后续不能看到低 speedup 就立即设计 scratch 专用硬件。要先判断：改变循环方向、保留状态或重排输出是否能消除 spill；只有软件无法消除时，scratchpad、局部状态 buffer 或融合操作才有硬件必要性。

### gem5 的适用边界

- 纯 compute kernel：speedup 方向可信，绝对 cycles 不能直接映射 Ara；
- 连续访存：能表达基本 traffic/cache 趋势，但不表达 Ara VLSU/VRF 提交；
- indexed、strided、vrgather、scratch、复合 reduction：更像高性能 RVV 上限，不是 Ara RTL 预测；
- `CustomSIMDLdSt.count` 是有解释力的敏感参数，但不是 Ara 的等价微架构参数。

如果要让 gem5 更接近 Ara，优先级不是继续微调 `simd_fus`，而是分别建模：

```text
unit-stride / strided / indexed 的不同吞吐；
VLSU 请求队列和 burst/单请求差异；
VRF bank/operand queue 冲突；
vector result commit 和 dependency chaining；
vrgather/MASKU 独立资源。
```

### 对后续硬件方向的排序

当前证据支持的顺序是：

1. 先研究 ModDown/NTT 中如何减少完整 modular dataflow 的中间结果往返；
2. 研究 strided stage layout 的 VLSU/写回路径，NTT sensitivity 已证明它会显著改变 speedup；
3. 把 VRF/operand/commit 作为两类扩展的共同约束；
4. 对 signed decomposition 先验证软件是否能消除 scratch，再决定是否需要硬件支持。

评价一个 extension 时，不能只看一个 leaf instruction 的 latency，而要看：

```text
它减少了多少完整数据流阶段；
是否绕过 VRF/commit 瓶颈；
对 composite workload 的收益是否仍然存在。
```
