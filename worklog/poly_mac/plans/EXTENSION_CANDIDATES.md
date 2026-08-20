# Poly MAC 小面积 RVV 扩展候选

最后更新：2026-07-18

本文只做候选筛选，不代表已经决定实现 RTL。所有候选必须以真实 FastKS held-full kernel 为软件 baseline：`N=256,digits=3,outTowers=10`，Ara HW `314,627 cycles`。

## 1. 证据约束

当前真实 kernel 已确认：

- held-full 与 product-only 的 Barrett product/reduction 主链均完整保留；
- held-full 额外包含 modular accumulation 的 add/mask；
- product-only 每个 digit 把两路 product 写入 scratch；
- 两者 Ara 周期仅相差 `1.24%`，因此不能把该差值解释成严格 arithmetic stage 占比；
- held-full 已经消除了主要的跨-digit accumulator/cj/setup 重复数据流。

所以候选不能再以“隐藏 accumulator”作为主要卖点，也不能只是把普通 `vmul + vadd` 换成一个名字不同的 MAC。RVV 本身已经提供 `vmul`、`vmulh/vmulhu` 和 MAC 类能力；新增部分必须对应 Barrett 中间结果、correction 依赖或无法由标准 RVV 消除的写回。

## 2. 候选总表

| 候选 | 消除的现有成本 | 新状态/硬件 | FastKS 复用 | ModDown 复用 | 软件替代程度 | 当前判断 |
|---|---|---|---|---|---|---|
| A. lane-local Barrett fused product/reduce | low/high product、quotient estimate、`q*mu` 中间结果和 correction 之间的显式 VRF materialization/依赖 | 每 lane 少量中间 datapath；不保存跨指令的大状态 | 高 | 高，需确认 ModDown reduction 形态 | 中 | 主候选，先做 cycle/area 上界 |
| B. modular product + conditional correction fusion | quotient 估计后的两次 compare/sub 和结果选择 | lane-local correction datapath、mask 处理 | 高 | 中-高 | 中 | 次候选，依赖 correction 是否真的形成关键路径 |
| C. internal accumulator / hidden accumulator | accumulator 的 VRF load/store 和显式累加边界 | 内部 vector accumulator 状态、边界指令 | 中 | 中 | 高；held-full 已用普通 RVV 捕获大部分收益 | 暂停，不作为主方向 |
| D. reduction metadata/setup cache | `q/mu/shift` 的重复标量计算和广播 | 小型 metadata cache/状态 | 中 | 中 | 高；metadata 已软件预计算 | 不做硬件扩展 |

## 3. 候选 A：lane-local Barrett fused product/reduce

### 可能的形式

不是为完整 FastKS 增加专用 accelerator，而是在现有 RVV lane 内提供一个受限的 modular product/reduction 数据路径，例如：

```text
(x, y, q, mu, shift) -> (x*y mod q)
```

或者更窄地只融合当前 generalized Barrett 中最稳定的一段：

```text
low/high product -> quotient estimate -> q * quotient -> correction
```

第一种形式编码简单但功能宽；第二种形式更贴近当前瓶颈，但需要定义中间结果和 50/51/60-bit 参数边界。

### 必须证明的收益

1. 减少哪些 vector register 中间值；
2. 是否减少 Ara 中真实的 dependency chain，而不仅是减少指令数；
3. 是否仍支持当前 50/51/60-bit modulus；
4. 是否能被 FastKS 和 ModDown 共享；
5. 增加的 lane-local multiplier/correction 逻辑是否小于一个完整独立 arithmetic block。

### 当前风险

- `vmulhu + vmul + shift/or + q*mu + correction` 可能已经被 Ara pipeline 部分重叠，指令删除不等于同等周期收益；
- 60-bit 路径需要保留当前 generalized Barrett 的边界处理；
- 如果只对当前 modulus 位宽硬编码，复用性和创新性都会变弱；
- 普通 RVV 软件若能通过更好的 register scheduling 完全消除收益，则不应进入 RTL。

## 4. 候选 B：只融合 correction

该候选不重新设计 128-bit product，而是保留现有 low/high product 和 quotient estimate，只把：

```text
r = t - qhat*q
if (r >= q) r -= q
if (r >= q) r -= q
```

压缩成 lane-local correction sequence。

它的优点是状态和接口较小，且可能同时适用于 FastKS/ModDown；缺点是当前 add-only 仅占 held-full 的约 `25.8%`，不能假定 correction 单独会带来大收益。必须先从 Ara 指令/依赖统计确认 correction 是否位于关键路径。

## 5. 候选 C：internal accumulator

VecR 已研究通过内部寄存器保存 accumulation state、在显式边界才 materialize 的 RVV 扩展，说明该思想本身已有直接相关先例：[VecR paper](https://eprints.gla.ac.uk/386005/)。

本项目的实验证据表明，held-full 已用标准 RVV loop interchange 把真实 FastKS 的两路 accumulator、`cj` 和 metadata residency 编译进 vector register；Ara 仍获得 `13.1635%` 净收益。因此：

- 该方向可作为对照和复用点；
- 但不能再把“内部 accumulator”本身作为本项目的主要创新点；
- 只有当后续发现 held-full 仍因 VRF 边界 materialization 受限，才重新评估它。

## 6. 候选 D：metadata cache

这部分已经由软件完成：`q/mu/shift` 在计时区外按 tower 预计算。把它做成硬件 cache 会扩大状态和控制复杂度，但当前没有证据表明它是 held baseline 的主要剩余成本。因此暂不做。

## 7. 文献边界

已有工作已经覆盖三类相邻思路：

- RVV 标准指令已经覆盖普通 vector multiply、high/low product 和 MAC，普通 fused MAC 不是充分新意：[RISC-V V specification](https://docs.riscv.org/reference/isa/unpriv/v-st-ext)。
- FHE/GPU 工作已经系统讨论 Barrett 变体、64-bit modular reduction 和数据复用；因此“优化 Barrett”必须具体到 RVV lane/dataflow 和真实 FastKS 约束，不能只宣称算法更快：[Accelerating Polynomial Multiplication for HE on GPUs](https://arxiv.org/abs/2209.01290)。
- 内部 accumulator/减少 VRF 往返已有 VecR 先例，不能将 hidden accumulator 单独包装成新颖点：[VecR](https://eprints.gla.ac.uk/386005/)。

当前尚未形成新颖性结论。下一步要做的是把候选 A/B 映射到已有 FastKS 和 ModDown 指令链，分别计算可删除的动态指令、依赖边和理论周期上界，再决定是否值得 RTL prototype。

## 8. 当前排序

```text
A. Barrett product/reduction fusion  >  B. correction fusion  >>  C. hidden accumulator  >  D. metadata cache
```

这个排序只是当前证据下的研究优先级，不是最终硬件结论。
