# G2 RTL 修改记录

最后更新：2026-07-23

## Prototype A 当前变更

- 新增 `rtl/g2_tail.sv`：实现 `lo_ab - qest*q` 和两次 conditional correction；无 q-state、无 Ara 主 RTL 修改。
- 新增 `rtl/tb_g2_tail.sv`：invalid path、50/51/60-bit 代表性边界和 10,000 个 deterministic cases。
- 测试参数通过显式输入提供，暂不代表最终 ISA 或 MFPU 接口。

## 2026-07-23 验证结果

使用 Verilator 5.020 编译并运行，代表性边界和 10,000 个 deterministic cases 全部 PASS。
本次只验证独立 arithmetic module；尚未证明 Ara decoder、MFPU pipeline 或 vector instruction 语义。

## 尚未修改

- `ara_pkg.sv`
- `ara_dispatcher.sv`
- `ara_sequencer.sv`
- `vmfpu.sv`
- `simd_mul.sv`

## 2026-07-23 Ara 接入

- `ara_pkg.sv`：增加暂定 `VBARRETT_TAIL` operation，并放入 MFPU multiplier operation 范围。
- `cva6_accel_first_pass_decoder.sv`：识别 `custom0` R-type prototype。
- `ara_dispatcher.sv`：将 `custom0 rd/rs1/rs2` 映射为 `vd/vs1/vs2`，限制为 unmasked/EW64。
- `simd_mul.sv`：EW64 路径实例化 `g2_tail`，复用现有 pipeline/result path；q 仍是 test parameter。
- `Bender.yml`：加入独立 `g2_tail.sv` source。
- 新增 `apps/fhe_g2_tail_proto`：手工发出 `custom0 v3,v1,v2` 的 bare-metal smoke app。

这一版尚未实现完整 Barrett product、可变 q-state、mask 或最终 ISA。

`2_lanes_512` Ara Verilator build 已成功生成：
`external_repos/ara/hardware/build_g2_proto/verilator/Vara_tb_verilator`。
`fhe_g2_tail_proto` ELF 也按项目固定 Clang/sysroot 流程编译成功；custom0 指令在 dump 中保留为 `0x0020818B`。full-system smoke 已启动，结果待回收。

## 2026-07-23 custom0 smoke 初次结果

使用 `-c 100000` 受控运行，程序输出到：

```text
before-vsetvli
before-load
before-custom0
```

未出现 `after-custom0`，随后达到 100,000-cycle stop。由此确认：ELF 装载、main、vsetvli 和两次 vector load 已通过；custom0 指令没有在当前 CVA6/Ara pipeline 中完成。定位原因为 dispatcher custom0 分支遗漏 `acc_resp_o.resp_valid`，CVA6 一直等待 accelerator response。该结果不能归因于 G2 arithmetic，也不能计为 Ara correctness PASS。

## 2026-07-23 custom0 smoke 修复后结果

初次停顿的根因已修复：`ara_dispatcher.sv` 的 custom0 分支补上
`acc_resp_o.resp_valid = 1'b1`。随后发现并修正 MFPU 操作数方向：Ara 的
`opa=vs1`、`opb=vs2`，因此 Prototype A 采用 `vs1=qest`、`vs2=lo_ab`。

使用项目固定 Ara 流程重新生成 `2_lanes_512` Verilator，并运行 `fhe_g2_tail_proto`。
结果为：

```text
before-custom0
after-custom0
after-store
[hw-cycles]: 2450
SUCCESS.
Core Test *** SUCCESS ***
Executed cycles: 8781
```

这证明 Prototype A 已通过当前 Ara full-system 的 decoder → dispatcher → MFPU
→ VRF writeback → load/store correctness smoke。它仍然不是最终 G2 结论：q 是
MFPU test parameter，尚未实现完整 Barrett product、可变 q-state、mask/tail
语义或 FastKS/ModDown workload cycle 对照。

## 2026-07-23 q-state Prototype B smoke

新增暂定 `VBARRETT_CFG` custom0 变体：`funct7=1` 从 scalar `rs1` 写入 MFPU q-state；
`funct7=0` 的 `VBARRETT_TAIL` 仍使用 `vs1=qest`、`vs2=lo_ab`。q-state reset fallback
为 `0x0003FFFFFFFFFFFF`，当前尚未定义 architectural context-save/restore。

使用与 reset fallback 不同的 q：`0x0003FFFFFFFFFFFD`，重新编译 app 和
`2_lanes_512` Ara Verilator，结果：

```text
N=8 q=1125899906842621
before-cfg
before-custom0
after-custom0
after-store
[hw-cycles]: 2878
SUCCESS.
Core Test *** SUCCESS ***
```

因此 q 配置确实参与了 tail correctness。相较固定 q smoke 的 2450 cycles，当前
8-lane config prototype 增加约 428 cycles（约 17.5%）；该开销包含 prototype
config 指令和测试程序边界，不能外推到 FastKS。当前 config 仍通过 MFPU vector
path 完成，并写入一个 dummy vector destination；进入 workload 前必须评估其真实
ISA/完成语义。

## 2026-07-23 Ara 接入

- `ara_pkg.sv`：增加暂定 `VBARRETT_TAIL` operation，并放入 MFPU multiplier operation 范围。
- `cva6_accel_first_pass_decoder.sv`：识别 `custom0` R-type prototype。
- `ara_dispatcher.sv`：将 `custom0 rd/rs1/rs2` 映射为 `vd/vs1/vs2`，限制为 unmasked/EW64。
- `simd_mul.sv`：EW64 路径实例化 `g2_tail`，复用现有 pipeline/result path；q 仍是 test parameter。
- `Bender.yml`：加入独立 `g2_tail.sv` source。

这一版尚未实现完整 Barrett product、可变 q-state、mask 或最终 ISA。

只有单元级测试通过后才接入上述文件。
