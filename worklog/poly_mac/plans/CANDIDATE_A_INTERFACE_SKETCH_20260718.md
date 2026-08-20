# Candidate A：lane-local Barrett 接口草案

最后更新：2026-07-18

本文是接口和边界设计，不是最终 ISA 提案，也不修改 Ara RTL。目标是判断 candidate A 是否能以小面积、RVV-compatible 方式同时覆盖 FastKS 与 ModDown。

## 1. 统一操作数需求

两类 kernel 的数学操作分别是：

```text
FastKS:  result = Barrett(cj, a_or_b; q, mu, shift_mode)
ModDown: result = Barrett(diff, pinv; q, mu, shift_mode)
```

因此最小硬件 datapath 需要支持：

1. vector × vector product；
2. vector × scalar product；
3. per-tower `q`、`mu`；
4. 50/51/60-bit modulus 的 shift/correction 规则；
5. 两次无分支 conditional correction；
6. RVV tail/mask 语义。

FastKS 和 ModDown 的 reduction core 是共享的，区别只在第二操作数是 vector 还是 scalar，以及 reduction 前后的 load/add/borrow dataflow。

## 2. 三种融合粒度

| 粒度 | 形式 | 可能减少 | 接口复杂度 | 当前判断 |
|---|---|---|---|---|
| G1 correction-only | `vmodcorr.vv vd, vs2` | 最后的 compare/masked-sub | 低 | 作为最小对照，不是主方向 |
| G2 quotient/correction | `vbarrett_corr.vv` | `qest*q`、remainder、correction 中间往返 | 中 | 需要暴露或隐含 q/mu，收益和复用性待证 |
| G3 full Barrett | `vbarrett.vv` + `vbarrett.vx` | low/high product 到最终 residue 的整条中间链 | 中-高 | 主候选，最适合 FastKS/ModDown 复用 |

G3 不是把一个普通 `vmul` 改名，而是让 low/high product、cross-word shift、quotient estimate、`qest*q` 和 correction 在 lane-local datapath 内完成，并只把最终 residue 写入目标 vector register。

## 3. 建议的最小原型接口

### 3.1 配置指令

```text
vbarrett.cfg   rs1=q, rs2=mu, imm=mode
```

每个 vector context 保存一组：

```text
q_state
mu_state
mode_state = {modulus-width / shift mode / correction mode}
```

`mode` 不直接编码四个 shift，而编码当前 generalized Barrett 所需的参数模式。原型有两种实现选择：

1. **显式 shift state**：同时保存 `n_shift/n7/n64/n764`，控制简单，状态略多；
2. **由 q 的 bit-width 派生**：保存 q 后由 leading-zero/shift logic 派生，状态少但增加控制路径。

第一版原型建议采用显式 shift state，避免把 60-bit correctness 风险和接口推导逻辑混在一起。

### 3.2 vector×vector

```text
vbarrett.vv vd, vs1, vs2, vm
```

语义：

```text
vd[i] = Barrett(vs1[i] * vs2[i], q_state, mu_state, mode_state)
```

FastKS 映射：

```text
vs1 = cj
vs2 = a 或 b
vd  = product/result 临时寄存器或 accumulator update 输入
```

### 3.3 vector×scalar

```text
vbarrett.vx vd, rs1, vs2, vm
```

语义：

```text
vd[i] = Barrett(vs2[i] * rs1, q_state, mu_state, mode_state)
```

ModDown 映射：

```text
vs2 = diff
rs1 = pinv
vd  = reduced output
```

这里 `rs1` 是普通 scalar source，不把 `pinv` 强行写入 vector register，正好保留 ModDown 的 vector×scalar 结构。

## 4. 是否融合 accumulator update

不建议第一版直接定义：

```text
vbarrett.mac vd, vs1, vs2
```

原因：

- held-full 已经通过标准 RVV 软件把 accumulator 保留在 vector register；
- 真实实验显示 product-only 与 held-full 只差 `1.24%`，不能证明 accumulator update 仍是主要成本；
- 直接融合 MAC 会把 Barrett reduction 收益和 accumulation 收益混在一起，难以验证；
- 也会降低对 ModDown 的复用。

第一版应只返回最终 modular product。FastKS 的 `vadd + correction` 继续由软件执行，这样可以单独测量 G3 对 product/reduction chain 的贡献。

## 5. 状态和上下文语义

`q/mu/shift` 是 per-tower 常量，但不是全局常量。接口必须明确：

1. 配置状态属于 vector architectural context，还是仅属于 Ara execution context；
2. trap、interrupt、线程切换时是否保存；
3. `vbarrett.cfg` 与后续 `vbarrett.vv/vx` 之间是否存在 ordering requirement；
4. 配置变更时，已有 reduction instruction 是否必须 drain；
5. mask/tail 是否完全沿用当前 RVV `vm`、`vl`、`vtype`。

研究原型可以先采用 bare-metal 单线程语义：`cfg` 后顺序执行 kernel，不处理抢占。但最终 ISA 方案不能忽略上下文保存，否则它不是可复用的 RVV 扩展。

## 6. 三种模型口径

| 模型 | 假设 | 用途 |
|---|---|---|
| G1 | 只消除 correction 的显式 mask/sub 依赖 | 最小面积下界 |
| G2 | 保留 low/high product，但 lane-local 完成 `qest*q + correction` | 中等复杂度 |
| G3 | lane-local 完成完整 Barrett，输出最终 residue | 主候选上界 |

当前 Ara 真实锚点：

- FastKS held：约 `20.48 cycles/product`；
- ModDown：约 `26.62 cycles/coefficient`。

后续分别对 G1/G2/G3 估算可删除的依赖边和最低可能 cycles，不把静态 instruction count 直接当成 cycle。

## 7. 当前建议

主原型接口选择：

```text
vbarrett.cfg
vbarrett.vv
vbarrett.vx
```

暂不加入：

- hidden accumulator state；
- `vbarrett.mac`；
- 大容量 metadata cache；
- FastKS-specific tower/key state。

理由是该接口最小程度地覆盖真实 FastKS 和 ModDown，共享 reduction datapath，并保持 held-full 软件 baseline 的可比性。

## 8. 进入 RTL 前的关卡

在修改 Ara RTL 前必须完成：

1. G1/G2/G3 的 cycle upper-bound 对比；
2. q/mu/shift 状态数量和 50/51/60-bit correctness 方案；
3. FastKS + ModDown 的复用矩阵；
4. instruction encoding 和 context-state 成本审计；
5. 证明标准 RVV scheduling 不能继续消除主要收益。
