# G2 Barrett Tail 最小 RTL Prototype 计划

最后更新：2026-07-23

## 目标

只回答一个问题：Ara 现有 MFPU multiplier 后面增加 lane-local Barrett tail，是否能在不引入大面积存储/独立 accelerator 的前提下正确工作。

## Prototype A：先证实 datapath

### 暂定接口

```text
g2_tail(vd, vs1, vs2, params)
```

其中 `params` 在第一版作为测试/原型输入，不先定义成最终隐式 architectural state。计算为：

```text
r0 = lo(a*b) - qest(a*b, params)*q
r1 = r0 >= q ? r0-q : r0
r2 = r1 >= q ? r1-q : r1
```

第一版只支持当前软件 reference 已覆盖的 50/51/60-bit 参数，参数生成仍在软件侧完成。

### 最小改动清单

1. 在 `ara_pkg.sv` 增加暂定 `VBARRETT_TAIL` operation；
2. 在 dispatcher 增加一个仅用于 prototype 的 decode 分支；
3. 在 sequencer 的 VFU/target/latency 相关判断中显式纳入该 operation；
4. 在 `vmfpu.sv` 增加 G2 的输入锁存、tail stage、valid/ready 和结果选择；
5. 复用现有 MFPU result queue、mask 和 VRF writeback；
6. 必要时在 `simd_mul.sv` 只增加 G2 的结果标记/旁路，不复制 multiplier；
7. 增加 unit-level testbench 和最小 bare-metal smoke app。

### 不在 Prototype A 中做

- 不实现完整 `vbarrett.cfg` architectural state；
- 不修改 OpenFHE；
- 不跑 N=4096 或完整 EvalRotate；
- 不添加第二个独立 64×64 modular multiplier；
- 不把第一版 cycle 结果外推为端到端收益。

## correctness 顺序

1. 组合/lane-level 50/51/60-bit 边界样例；
2. 随机测试，与 `software/g2_reference.c` 对拍；
3. mask、vl 小于 VLEN、tail agnostic/undisturbed；
4. multiplier pipeline backpressure；
5. 连续 G2 指令之间的结果依赖；
6. FastKS N=256 单 tower/单 digit smoke；
7. 只有前六项通过，才考虑 q-state Prototype B。

## Prototype B：再验证 q-state

若 Prototype A 通过，再引入：

- `cfg(q, mu, shift)`；
- cfg→G2 的显式 ordering；
- tower 切换时的 state update；
- Q/P、`sizeQl<sizeQ` 的非平凡 mapping；
- flush/exception/context 边界。

Prototype B 的成功不自动意味着最终 ISA 合理；还需要 context-save、编译器暴露方式和多 lane state 复制的成本审计。

## 进入/停止条件

进入 Prototype A 的条件：阶段 2 审计确认 MFPU/VRF 可复用，且 tail 规模保持 lane-local。

停止条件：需要独立大 SRAM、独立大乘法阵列、无法维持 RVV mask/vl 语义，或 q-state ordering 成本超过可解释范围。

## 预计产出

- `RTL_CHANGELOG.md`：实际修改的 RTL 文件和语义；
- `G2_RTL_CORRECTNESS.md`：对拍矩阵和失败记录；
- `G2_CYCLE_AREA_EVALUATION.md`：仅在 correctness 通过后记录周期/面积/时序。

