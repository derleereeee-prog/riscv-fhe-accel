# FastKS-direct 真实形态实验计划

日期：2026-07-13
状态：计划冻结，待实现

## 1. 核心问题

在保持真实 FastKS 算术顺序、两路输出、digit/tower 层次和每个 tower modulus 不变的前提下，比较：

1. `per-digit writeback`：每个 digit 分别更新并写回 `cTilda0/1`；
2. `held-acc / tower-outer`：固定 tower 和 coefficient chunk，将两路 accumulator 保持在 vector register 中，按原顺序处理全部 digits 后一次写回。

本实验只判断真实形态下的软件 dataflow reuse 及其剩余成本，不直接评价 OpenFHE 对象层开销，也不提前设计 RTL/ISA。

## 2. 必须保留的真实结构

主配置来自当前 CKKS benchmark：

| 参数 | 主实验值 |
|---|---:|
| ring dimension `N` | 4096 |
| digits | 3 |
| `sizeQ` | 7 |
| `sizeP` | 3 |
| output towers `sizeQlP` | 10 |
| accumulators | 2 (`cTilda0`, `cTilda1`) |
| modular MAC 数量 | `2 × 3 × 10 × N = 60N` |

必须同时保留：

- 每个 digit 使用不同的 `cj`；
- 同一个 `cj` 在 `bj` 和 `aj` 两路乘法之间只复用一次；
- 每个 tower 使用自己的 `q/mu/shift` 参数，包括 50/51/60-bit 路径；
- Q tower 与 P tower 的 evaluation-key pointer 映射；
- 每个系数的累加顺序严格为 `digit 0 → 1 → 2`；
- `cj/aj/bj` 通过 pointer table 传入，不假设所有 OpenFHE polynomial 物理连续。

`N=256` 仅用于 bring-up 和快速定位错误；阶段结论必须以 `N=4096` 主配置为依据。若主配置超过 Ara 链接区或 L2 容量，先记录真实 working-set 与容量冲突，再设计不改变访问顺序的分批装载方案，不能静默缩小 N 代替主结果。

主 kernel 最小 working set 为 90 个输入 polynomial（30 个 `cj`、30 个 `aj`、30 个 `bj`）加 20 个输出 polynomial，共 `110 × 4096 × 8 = 3,604,480 bytes`，约 3.44 MiB；若同时保留 scalar oracle 输出，则约 4.06 MiB。容量审计必须以此为下界。

## 3. 两个严格对照 kernel

### A. per-digit writeback baseline

```text
for digit j = 0..2:
  for tower i = 0..9:
    acc0[i] = PolyMAC(acc0[i], cj[j][i], bj[j][key_idx(i)], q[i])
    acc1[i] = PolyMAC(acc1[i], cj[j][i], aj[j][key_idx(i)], q[i])
```

direct baseline 使用相同 raw pointers 和同一 Barrett core；每次 PolyMAC 显式 load/store accumulator。它保留原 OpenFHE 的 digit-outer 更新语义，但不把 `NativePoly` 临时对象构造/拷贝计入本轮 dataflow 对照。

其中 `key_idx(i) = i`（Q towers），`key_idx(i) = sizeQ + i - sizeQl`（P towers）。

### B. held-acc / tower-outer

```text
for tower i = 0..9:
  load q[i], mu[i]
  for coefficient chunk:
    load acc0, acc1
    for digit j = 0..2:
      load cj[j][i] once
      load bj[j][key_idx(i)]; acc0 += cj*bj mod q
      load aj[j][key_idx(i)]; acc1 += cj*aj mod q
    store acc0, acc1
```

held kernel只允许改变 loop order 和寄存器驻留，不改变 Barrett 算法、modular correction 次数、输入、编译选项或计时边界。两路 product 先采用顺序计算，以控制峰值寄存器压力；交错调度只能作为后续独立变体，不能混入主对照。

## 4. 公平性与 correctness

### 4.1 同一输入与计时边界

- 两个 kernel 共用同一份 `cj/aj/bj`、tower 参数和零初始化输出；
- 输入覆盖 full-range `[0,q)`，并为每种 modulus 注入 `q-1`、`q/2` 等边界组合；
- 输出清零分别报告 `kernel-only` 和 `zeroing + kernel`，主 dataflow 比较采用 kernel-only；
- allocation、随机数据生成和 correctness 检查均在计时区外；
- 固定工具链、Ara `2_lanes_512` 和优化参数；每个配置至少重复 3 次，记录 median 与范围。

### 4.2 scalar oracle

使用 `__uint128_t` 逐 tower、逐 digit 计算：

```text
ref0 = (ref0 + cj*bj) mod q
ref1 = (ref1 + cj*aj) mod q
```

必须逐元素比较两路输出的全部 10 towers。任何 mismatch 先按 `tower/digit/coefficient/modulus` 缩小，不运行性能主实验。

### 4.3 mapping 检查

driver 显式建立 `cj_ptr[j][i]`、`aj_ptr[j][i]`、`bj_ptr[j][i]`。Q/P key index mapping 单独做可识别数据测试，避免顶层 `sizeQl == sizeQ` 时错误映射因 index 恰好相同而漏检；至少再构造一个 `sizeQl < sizeQ` 的 correctness-only case。

## 5. 实施顺序与关卡

### 阶段 0：容量和接口审计

- 计算主配置静态 working set、Ara L2/linker 容量和对齐需求；
- 冻结 tower metadata 与 pointer-table 接口；
- 不复制 Barrett 实现，提取/复用同一个 `barrett_mul_vl` core。

通过条件：主配置可直接放置，或明确得到可验证的分批方案。

### 阶段 1：scalar + per-digit baseline

- 实现两路 scalar oracle；
- 实现 direct per-digit writeback RVV baseline；
- 先跑 `N=256, digits=3, towers=10` 的所有 modulus 与 mapping correctness。

通过条件：两路、全部 towers 全元素一致。

### 阶段 2：held-acc kernel

- 实现 tower-outer/chunk-inner/digit-inner 两路 held kernel；
- 保证 `cj` 在 a/b 两路间复用；
- 与阶段 1 使用完全相同的 driver、输入和计时边界。

通过条件：scalar、baseline、held 三者逐元素一致。

### 阶段 3：编译后证据

检查反汇编和 stack frame：

- 两路 accumulator 是否真的跨 3 digits 留在 vector register；
- 是否出现 vector spill/reload；
- `cj` 是否只 load 一次并服务两路 product；
- `q/mu` broadcast、`vsetvli`、accumulator load/store 各减少多少；
- Barrett multiply/reduction/correction 主链是否完全保留。

若发生 spill，不先归咎于硬件；先比较顺序两路计算、缩短 live range 和显式 helper inline。

### 阶段 4：Ara 主实验

运行顺序：

1. `N=256` 完整矩阵，验证计数与趋势；
2. `N=4096, digits=3, towers=10` per-digit baseline；
3. 同配置 held-acc；
4. 必要时按 50/51-bit 与 60-bit tower 分组复测，用于解释 aggregate，不能替代整体结果。

大配置允许长时间运行，不设置人为短 timeout；日志独立保存，不覆盖默认 binary 和既有结果。

### 阶段 5：分析与决策

至少报告：

- scalar、RVV software、Ara HW cycles；
- total cycles、cycles/coefficient-MAC、两种 dataflow 的相对变化；
- kernel-only 与包含 output zeroing 的结果；
- 50/51/60-bit tower 的分组贡献；
- 指令、访存、spill 和依赖链变化；
- 相对 synthetic held-acc 结果的相符点与反例。

## 6. 预注册判断规则

- held-acc 若在真实主配置上稳定获益，只能先归因于两路 accumulator、tower 参数及 `cj` 双路复用形成的整体 dataflow reuse；不能直接归因于 VRF 或单一访存。
- held-acc 若收益很小或变慢，优先检查 `digits=3` 固定成本、两路寄存器压力、spill 和真实 `cj` 不可跨 digit 复用，而不是否认 synthetic 数据。
- 无论 held-acc 收益大小，只有反汇编确认重复 dataflow 已被移除后，才能用剩余 cycles 判断 product/reduction 主链。
- 只有真实 direct kernel 仍显示显著且不可由软件消除的 multiply/reduction 成本，才进入小面积 lane-local 扩展候选；否则停止 accumulator 类硬件方向。
- 本轮结果仍不是完整 EvalRotate 收益。OpenFHE raw-pointer/layout 只作为可选的 host-side 一致性验证；不把完整 OpenFHE 搬到 Ara，也不把 OpenFHE 注入作为当前 Poly MAC 主线的必要关卡。

## 7. 本轮产出

- FastKS-direct scalar oracle、per-digit RVV、held-acc RVV 三套实现；
- 独立 correctness 与 Ara 日志；
- 主配置结果表和反汇编分析；
- 更新 `INDEX.md`、`../../archives/phase/2026-07-13_to_07-18/poly_mac/STAGE_CONCLUSIONS.md` 和 `SCHEDULE.md`；
- 明确结论：继续研究 lane-local modular MAC/reduction，或有证据地停止该硬件方向。
