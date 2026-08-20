# Ara G2 Barrett Tail 插入点审计

最后更新：2026-07-23

## 结论先行

G2 不是一个只改 VALU 的“小修补”。现有 Ara 已经提供了可复用的三类基础设施：

1. MFPU 的 64-bit SIMD multiplier；
2. MFPU 到 result queue/VRF 的正常写回路径；
3. 标准 RVV 的 mask、vl/vtype 和 lane 分发机制。

但 G2 仍必须新增一条受控的 post-multiply tail，并修改 decoder、operation enum、sequencer/FU routing、MFPU 的 valid/ready/result/latency 和 clock-gating 判断。最需要谨慎的不是乘法器，而是 `q/mu/shift` 的状态语义和跨指令 ordering。

因此当前判断是：**值得进入最小 RTL prototype，但第一版不能直接宣称最终 ISA，也不能把 q-state 设计成未经验证的全局隐式状态。** 第一版应先证明 lane-local arithmetic tail 能复用 Ara 的 MFPU/VRF pipeline；q-state 采用显式、可测试的 prototype 接口，待 datapath 通过后再冻结架构语义。

## 1. 现有 operation/FU 结构

`external_repos/ara/hardware/include/ara_pkg.sv:126-174` 的 `ara_op_e` 只包含标准 RVV integer/multiply/div/floating/mask/load/store 操作，没有 G2 或 custom operation。

`external_repos/ara/hardware/src/ara_sequencer.sv:239-250` 通过连续 enum 范围选择 VFU：`[VADD:VWREDSUM]` 进入 VALU，`[VMUL:VFWREDOSUM]` 进入 MFPU。G2 需要 `qest*q`，所以自然归入 MFPU；若把新 enum 放在现有范围之外，不能只添加 enum，还必须同步修改这些范围判断。

`ara_sequencer.sv:256` 之后的 `target_vfus` 也按 operation 范围生成目标 FU。该表和所有依赖 enum range 的 hazard/target 判断必须一起审计，不能只改 `vfu()`。

## 2. Decoder 和指令入口

`external_repos/ara/hardware/src/ara_dispatcher.sv:699-735` 的 OPIVV 路径读取 `vs1/vs2/vd/vm`，再按 `func6` 映射到标准 `ara_op_e`。当前没有 custom opcode handling；OPIVX 也只是标准 scalar/vector 形式。

所以 `vbarrett.tail vd,vs1,vs2,vm` 至少需要：

- 一个暂定编码；
- dispatcher decode 分支；
- `ara_req.op` 新值；
- 非法编码、`vd=v0`、mask 和 vtype 行为的定义。

第一版不把编码当作最终 ISA。测试阶段可以使用项目已有的手工汇编/内联编码路径，先验证硬件语义，避免过早绑定 compiler/toolchain。

## 3. MFPU 和 multiplier 可复用部分

`external_repos/ara/hardware/src/lane/vmfpu.sv:339-348` 已将三路 operand（`op_a/op_b/op_c`）、mask 和 operation 锁存到 SIMD multiplier 输入流水。`simd_mul.sv:60-91` 也会把 operand、operation、mask、valid 一起流水化。

现有 `simd_mul` 的 EW64 multiplier 产生 128-bit intermediate；标准 VMUL/VMULH/VMULHU 选择低/高半部，VMACC/VMADD 使用低半部加 `operand_c`。这能复用乘法资源，但不能直接实现 G2：

```text
lo_ab - qest*q → conditional correction × 2
```

VMACC 的 `+ operand_c` 没有 quotient estimate、乘法后的比较和 masked subtract 语义。G2 需要在乘法输出后增加一个 lane-local tail stage，至少包含减法、比较/借位判断和最多两次条件减法。

## 4. 结果、mask 和 VRF 写回

`external_repos/ara/hardware/src/lane/vector_fus_stage.sv:103-190` 显示 VALU/MFPU 都使用统一的 operand queue、result request/address/data/byte-enable/grant 和 mask 接口。

`vmfpu.sv:1400-1403`、`1575-1605` 则负责 unit ready、valid、result、mask 到 result queue 的选择。若 G2 被放进 MFPU，输出可以复用现有 MFPU result queue 和 VRF writeback，不需要新 VRF port。

但新 operation 必须被加入所有相关的：

- multiplier input valid/ready；
- result queue ready/valid/result/mask selection；
- latency hazard；
- clock-gating enable；
- flush、exception 和 instruction-done 路径。

特别是当前 `vmul_out_ready` 和 result case 使用 `[VMUL:VSMUL]` 范围。若 `VBARRETT_TAIL` 不放在这个连续范围内，G2 会出现“被 decoder 接受但 MFPU 不接收结果”的结构性错误。

## 5. q-state 的真实成本和语义风险

G2 需要每个 tower 的 `q/mu/shift`。FastKS 中这些参数随 Q/P tower 变化；不能假设一个全局固定 q，也不能把 `sizeQl<sizeQ` 的 Q/P 映射隐含进 datapath。

如果采用隐式 `vbarrett.cfg`：

- 需要在 MFPU 或 lane 上增加 state register；
- 需要定义 cfg 与 tail 的 ordering；
- 需要定义 cfg 是否等待所有旧 vector instruction 完成；
- 需要定义 lane 之间是否各自复制 state；
- 需要定义 trap/flush/context switch 时 state 是否可见、是否需要保存；
- 需要处理不同 tower 间连续切换造成的 state hazard。

这些成本目前没有实验依据，不能在第一版直接假定“只有几个寄存器”。

## 6. 推荐的最小 prototype 边界

分两步，避免把 datapath feasibility 和最终 state/ISA 语义混在一起：

### Prototype A：功能 datapath

- G2 operation 暂时进入 MFPU；
- 复用现有 64-bit SIMD multiplier 和正常 result/VRF 路径；
- `q/mu/shift` 通过 test-only/显式 prototype operand 提供；
- 只验证每个 lane 的 50/51/60-bit tail arithmetic、mask、vl/tail 和 backpressure；
- 不形成最终 opcode、context-save 或 workload speedup 结论。

### Prototype B：q-state

- 只有 Prototype A 通过后才引入 `vbarrett.cfg`；
- 先限制为单 lane-context、显式同步 cfg 指令；
- 为 cfg→tail 增加明确的 scoreboard/ordering；
- 用 FastKS 的真实 tower 序列验证 q-state 切换；
- 之后才评估是否值得成为可复用 RVV extension。

这个顺序保留了“RVV-based、非大面积”的原则，同时避免用一个未经验证的隐式状态方案掩盖真正的 datapath 成本。

## 7. 阶段 2 审计结论

| 项目 | 结论 |
|---|---|
| 乘法资源 | 可复用现有 MFPU EW64 SIMD multiplier，但不能复用标准 VMACC 语义 |
| reduction tail | 必须新增 lane-local subtract/compare/correction stage |
| VRF/writeback | 可复用现有 MFPU result queue 和 VRF 写回 |
| mask/tail | 可复用现有 mask pipeline，但需验证 G2 result timing |
| decoder/ISA | 必须新增 decode 和暂定 operation；不应先冻结最终编码 |
| q-state | 是主要架构风险，不能只按“少量寄存器”估算 |
| 面积判断 | 目前只能说“可能小于独立 modular multiplier”，尚不能称为小面积已证实 |
| 下一关 | 进入 Prototype A 的 RTL 最小修改设计，不启动大规模 workload |

