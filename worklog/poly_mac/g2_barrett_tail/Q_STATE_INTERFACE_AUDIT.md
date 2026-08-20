# G2 q-state 接口审计

最后更新：2026-07-23

## 结论

当前 Prototype A 的固定参数 `G2PrototypeQ` 不能进入真实 FastKS/ModDown：
真实 workload 在 tower 间切换 `q`，而当前 `simd_mul` 只从 elaboration-time parameter
读取一个 q。

## 两个候选方案

### 候选 A：显式第三 vector 输入

数学上最直接，但当前 Ara 的 `vfu_operation_t` 只有 `vs1`、`vs2` 和可选的 `vd_op`
三个 operand queue 位置，且 `vd_op` 与目的寄存器共享同一 `vd` 字段。G2 同时需要：

```text
qest + lo_ab + q → vd
```

因此不能在不扩展 operand request/encoding 的情况下安全地把第三个独立 q vector
接入。把 q 每个 coefficient 重新 load 到现有两个输入之一会丢失 `qest` 或 `lo_ab`，
不能作为公平 workload 实验。

### 候选 B：每条 vector instruction 使用 q-state

建议采用：

```text
vbarrett.cfg   # 每个 tower 切换一次 q
vbarrett.tail  # vs1=qest, vs2=lo_ab
```

q-state 必须位于 MFPU/相关 lane datapath 的明确状态点，并满足：

- `cfg` 在 `tail` 前有程序顺序保证；
- tower 切换时不会读取旧 q；
- q-state 的 context-save/restore 语义被记录；
- 只支持 EW64，初版不支持 mask/tail 变化以外的隐式行为；
- `cfg` 不进入每 coefficient 的 operand/load 关键路径。

## 已完成的最小验证

已实现暂定 `VBARRETT_CFG` custom0 变体：`funct7=1` 从 scalar `rs1` 写入 MFPU q-state，
随后 `funct7=0` tail 读取该状态。使用不同于 reset fallback 的 q 完成 full-system
correctness PASS。该实现仍是 prototype：config 经过 MFPU vector path，并写 dummy
destination；尚未定义最终 ISA、context-save/restore 和更严格的 config/tail ordering。

## 推荐实施顺序

1. 先只实现 `vbarrett.cfg` 的状态写入和单指令 state-readback smoke；
2. 用一个真实 50/51/60-bit tower 做 N=256 tail correctness；
3. 再做 Q tower/P tower 各一个 tower 的 q 切换 correctness；
4. 最后才把 tail 替换进 FastKS/ModDown，并测 cycles。

若 `cfg` 无法沿现有 Ara vector-instruction completion 机制安全实现，则 G2 只能保留
为 fixed-q Prototype A 证据，不继续伪造 workload speedup。
