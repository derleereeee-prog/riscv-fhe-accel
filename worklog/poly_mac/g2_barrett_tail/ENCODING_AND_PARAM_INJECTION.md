# G2 Prototype 编码与参数注入冻结前审计

最后更新：2026-07-23

## 已确认事实

项目已有 RISC-V custom opcode 常量，位于：

- `external_repos/ara/apps/common/encoding.h:940-987`
- `external_repos/ara/apps/riscv-tests/env/encoding.h:777-824`

其中 `custom0` 的 opcode 是 `0x0b`，并已有 `custom0_rd_rs1_rs2` 等 R-type mask。也就是说，软件侧可以用手工 `.word`/内联编码发出 prototype 指令；此前“没有 custom opcode handling”指的是 Ara `ara_dispatcher.sv` 当前没有把 custom opcode 解码成 Ara operation，不是软件 encoding 常量不存在。

## Prototype A 暂定选择

第一版采用 `custom0` 作为实验入口，但不把它当作最终 ISA：

```text
custom0 rd, rs1, rs2
```

字段复用 `rd/rs1/rs2` 作为 `vd/vs1/vs2` vector register index。由于 custom0 的基础 R-type 没有标准 vector `vm` 字段，Prototype A 固定为 unmasked、EW64、完整 `vl` smoke。Prototype A 中 `vs2` 提供 `lo_ab`，`vs1` 提供 `qest`，q 使用 MFPU 的 test parameter；mask、tail、真实 vtype 和可变 q 通过后续 vector-encoding/q-state 版本补齐。这样第一关只验证 Ara pipeline 是否能承载 tail arithmetic。

## 参数注入

Prototype A 不使用隐式 q-state。参数注入只用于测试：

1. driver 将 `q/mu/shift/n7` 写入预先约定的 lane-local test registers 或显式 operand；
2. G2 指令只消费当前测试上下文；
3. 每次测试开始前清空/重置参数；
4. correctness 日志必须记录参数和 tower，不允许把参数变化隐藏在 binary 中。

具体寄存器地址和 RTL port 尚未冻结，须在 `RTL_CHANGELOG.md` 中随实际修改记录。若需要新增 CSR 或 memory-mapped state，应先证明不影响 MFPU pipeline ordering。

## 不采用的方案

- 不直接把 `vbarrett.cfg` 作为第一版 custom instruction；它会同时引入 state visibility、flush、context-save 和 ordering 问题。
- 不把 q 放入普通 `vs1/vs2` 的第三个隐式 vector register；这会改变 operand queue/hazard 语义，且不能表达 `mu/shift`。
- 不修改系统 compiler；prototype 使用项目已有固定 Ara 编译流程和手工编码 helper。

## 下一步

先在不改 RTL 的情况下生成并反汇编一个 `custom0` smoke instruction，确认项目 assembler/compiler、ELF 和 dispatcher 可见的字段一致；随后才编辑 `ara_pkg.sv`/`ara_dispatcher.sv`。如果 custom0 不能安全承载 vector register 操作，则退回到保留字段的 OPIVV encoding，不能继续凭假设改 RTL。
