# Candidate A 进入 RTL 前审计

最后更新：2026-07-18

## 1. 三种粒度的实际覆盖

按照最终 ELF，而不是只按 C 源码计数：

| 粒度 | FastKS 每次 product 可触及 | ModDown 每次 reduction 可触及 | 备注 |
|---|---:|---:|---|
| G1 correction-only | 4 条 vector instruction | 6 条 vector instruction | ModDown 多 2 条 `vmnot.m` |
| G2 quotient/correction | 6 条 | 8 条 | `qest*q`、remainder、全部 correction |
| G3 full Barrett | 16 条 | 18 条 | 包含完整 low/high product 到 correction |

G3 的 `16/18` 是 instruction-level upper bound，不是 cycle。G2 是一个更小的 lane-local datapath：保留前面的 `x1/q_est` 软件计算，只在 `qest*q → remainder → correction` 段避免 VRF 往返和跨 VFU dependency。

## 2. cycle 上界重算

以真实周期为锚点：

- FastKS held：`20.48 cycles/product`；
- ModDown：`26.62 cycles/coefficient`。

若假设对应 operation 全部位于暴露关键路径：

| 粒度 | FastKS direct 上界 | ModDown direct 上界 | 解释 |
|---|---:|---:|---|
| G1 | `20.48-4=16.48`，约 1.24x | `26.62-6=20.62`，约 1.29x | correction-only |
| G2 | `20.48-6=14.48`，约 1.41x | `26.62-8=18.62`，约 1.43x | qest*q + correction |
| G3 | `20.48-15=5.48`，约 3.74x | `26.62-17=9.62`，约 2.77x | 将整段压成 1 个 fused operation 的乐观模型 |

G3 的结果是极宽松上界；它不能作为 RTL 预期。G2 的上界较有限但更符合“小面积扩展”的约束，也能覆盖 FastKS/ModDown 的共同 reduction 尾段。

## 3. 状态成本

### 3.1 显式状态

最保守的 `vbarrett.cfg` 状态为：

```text
q       64 bit
mu      64 bit
n_shift 6 bit
n7      6 bit
n64     6 bit
n764    6 bit
mode    若干 bit
```

合计约 153 bit，不包括控制 valid/ordering 状态。对每个 vector context 保存一份即可；Ara lane 内只需要把状态广播到参与计算的 lane。若按 `q` 的最高位派生 shift，可减少状态，但增加控制路径和 60-bit correctness 风险。

### 3.2 G2 的状态削减

G2 只需要 `q`；`qest` 和 `lo_ab` 作为 vector 输入，`q* qest` 使用已有 scalar q 状态。`mu` 和 shift 仍由软件执行，不进入 G2 datapath。

因此 G2 的状态和控制明显小于 G3，且不会重新实现 generalized Barrett 的前半段。

## 4. 操作数和复用矩阵

| 接口 | FastKS | ModDown | 是否必须 |
|---|---|---|---|
| vector×vector full Barrett | `cj × a/b` | 不直接需要 | G3 必须 |
| vector×scalar full Barrett | 不直接需要 | `diff × pinv` | G3 必须 |
| vector `lo_ab` + vector `qest` + scalar q correction | 可由 `cj/a/b` 软件生成前两者 | 可由 `diff/pinv/mu` 软件生成 | G2 共同覆盖 |
| q/mu/shift 配置 | 每 tower 变化 | 每 tower 变化 | G3 |
| q 配置 | 每 tower 变化 | 每 tower 变化 | G2 |

G2 的接口对两个 workload 都是同一个 vector correction datapath；G3 则需要同时支持 vv/vx 乘法入口和完整 shift/reduction 状态。

## 5. encoding 与上下文风险

### G2

建议的原型形式：

```text
vbarrett.tail vd, vs1, vs2, vm
```

其中：

```text
vs1 = lo_ab
vs2 = qest
q   = q_state
vd  = lo_ab - qest*q，并完成两次 correction
```

它可以使用 vector arithmetic 类 custom opcode 的 `vd/vs1/vs2/vm` 字段，不需要额外 scalar operand。`q_state` 通过配置指令写入。

### G3

建议形式仍是：

```text
vbarrett.vv vd, vs1, vs2, vm
vbarrett.vx vd, rs1, vs2, vm
```

但 `q/mu/shift` 不能同时放进普通 vector instruction 的现有寄存器字段，必须依赖隐式配置状态或增加多条配置/阶段指令。G3 的 encoding 和 context-state 风险明显更高。

无论 G2/G3，原型必须明确：

- `vl/vtype/vm/tail` 沿用 RVV；
- `cfg` 后的 reduction 指令有顺序保证；
- trap/context switch 是否保存 q-state；
- 配置改变前必须 drain 旧 reduction 操作。

## 6. 关卡判断

当前不建议直接做 G3 RTL：

1. G3 的收益上界高，但需要更宽的 datapath 和更多隐式状态；
2. G3 同时改变 product、shift、quotient 和 correction，验证归因困难；
3. 60-bit generalized Barrett 会把 correctness 风险集中到新硬件；
4. 现有数据还没有证明完整 16/18-operation chain 都暴露在 Ara critical path。

当前建议先把 **G2 作为第一 RTL/cycle prototype**：

- 小状态：只需 q-state；
- 共同复用：FastKS/ModDown 都能使用；
- 归因清晰：只替换 `qest*q + remainder + correction`；
- 可作为 G3 的下界和接口验证平台。

如果 G2 的 cycle/area 结果显示收益不足，再决定是否有理由扩大到 G3；不能反过来先实现 G3 再寻找收益。
