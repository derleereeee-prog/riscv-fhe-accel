# 最小真实 FastKS 受控实验设计

日期：2026-07-18  
状态：首轮矩阵完成；三组均 SUCCESS；进入候选收敛阶段

## 1. 目的

在真实 FastKS-direct 的两路 accumulator、3 digits、Q/P 多 tower 结构中，把 held-acc 之后的剩余成本进一步分成：

- Barrett modular product/reduction；
- modular add/correction；
- accumulator/cj/key 的 memory/dataflow；
- loop、dependency 和控制。

本实验只用于 Ara direct-kernel 成本归因，不宣称完整 OpenFHE 或 EvalRotate 端到端结果。

## 2. 固定条件

所有变体统一使用：

- Ara `2_lanes_512`；
- `N=256`，仅作为受控诊断规模；
- `digits=3`、`sizeQ=7`、`sizeQl=7`、`sizeP=3`、`outTowers=10`；
- 同一输入、同一 pointer layout、同一 Q/P modulus 集合；
- 每个 tower 的 `q/mu/shift` 在计时区外预计算；
- `reps=1`；
- 初始化、清零、scalar oracle 和 correctness 检查在计时区外；
- 不改变 Barrett 实现，不改变真实 product 数量，除诊断变体明确标注“非 correctness 路径”。

## 3. 实验矩阵

### A. 已有完整对照

| 变体 | loop/dataflow | arithmetic | correctness | 用途 |
|---|---|---|---|---|
| full per-digit | digit/tower outer，每次 Poly MAC load/store acc | 完整 Barrett + modular add | 必须通过 | 原始软件 baseline |
| full held-acc | tower/chunk outer，acc/cj/q/mu 复用 | 完整 Barrett + modular add | 必须通过 | 当前最佳软件 baseline |

这两项已有 Ara 证据，不立即重复；只有后续诊断变体发现口径问题时才重跑 N=256。

### B. arithmetic 诊断变体

| 变体 | 保留 | 替换/移除 | correctness | 用途 |
|---|---|---|---|---|
| held raw-product | held 的真实 pointer/layout、两路 acc、3 digits、10 towers 和全部 loads/stores | Barrett product 替换为低位或 widening raw multiply；保留累加 | 仅性能诊断，不能与 modular oracle 比较 | 估计 modular product/reduction 链的增量 |
| held product-only | held 的 `cj/a/b` 访问和 tower/digit 顺序 | 保留 Barrett product，输出到 scratch；去掉 acc add/correction | product 输出可单独做 oracle | 估计完整 held 中 product 主链成本 |
| held add-only | held 的 acc/dataflow 和同样的 digit/tower 顺序；输入改为预先生成的 `[0,q)` product | 去掉 Barrett product，仅保留 modular add/correction | 必须通过独立 add oracle | 估计 accumulator add/correction 的边际成本 |

`held raw-product` 只作性能诊断，因为 raw 乘法的数值域与模 q 结果不同；它不能用于 correctness，也不能直接称为真实 FHE kernel。`held product-only` 和 `held add-only` 的 cycle 只能与相同 layout/loop 变体比较，不能与独立旧 leaf kernel 直接相加。

### C. 可选的 dataflow 对照

只有 B 矩阵结果出现矛盾时才实现：

- held 但禁止 `cj` 在两路之间复用；
- held 但每个 digit 重新 broadcast `q/mu`；
- held 但保留 acc 跨 digit，强制恢复中间 acc store/load。

这些变体用于分离 held-acc 的组合收益，不作为主线 benchmark 扩张。

## 4. 计时和输出

每个 binary 只测一个变体，输出：

- scalar/reference cycles（适用时）；
- RVV software cycles；
- Ara hardware cycles；
- correctness 状态；
- coefficient-product 数量；
- cycles/product；
- 编译后 vector memory、Barrett、setup 和 spill 统计。

Ara 侧必须沿用项目固定流程：先在 `external_repos/ara/apps` 编译 ELF，再在 `external_repos/ara/hardware` 单独运行 Verilator。每个变体保存独立 ELF、dump、build log 和 run log。

## 5. 判定规则

令 `T_full` 为 held full、`T_prod` 为 held product-only、`T_add` 为 held add-only，比较时只做方向性分析：

- `T_full` 与 `T_prod` 接近，且 `T_add` 明显较小：product/reduction 是强候选；
- `T_full - T_prod` 明显，且 add-only 与 full 的 layout 统计一致：acc add/correction 不能忽略；
- raw-product 与 full 差距很小：说明 product/reduction 不是主要剩余项，优先检查 dependency/memory；
- 诊断变体之间结果矛盾：保留矛盾，先检查寄存器压力、spill、mask policy 和计时边界，不强行归因。

任何情况下都不能把独立 kernel cycle 直接相加得到完整 FastKS 的严格 stage 分解。

## 6. 停止条件

满足以下任一条件即可停止新增实验并进入判断：

1. held full、product-only、add-only 的趋势已经稳定指向一个主要剩余成本；
2. 诊断变体的差异主要来自改变了数据流或寄存器压力，无法提供更强归因；
3. 结果已经足以判断是否存在软件无法继续消除的 lane-local product/reduction 机会。

在停止条件满足前，不运行新的 `N=4096` 大任务，不进入 RTL/ISA prototype。

## 7. 实验结果（2026-07-18）

固定 `N=256,digits=3,sizeQ=sizeQl=7,sizeP=3,outTowers=10,reps=1`，三组均 correctness `SUCCESS`：

| 变体 | Ara HW cycles | cycles / coefficient-product |
|---|---:|---:|
| held full | 314,627 | 20.48 |
| held product-only | 318,538 | 20.74 |
| held add-only | 81,305 | 5.29 |

该真实形态共有 `10×3×2×256=15,360` 个 coefficient products。product-only 比 held full 仅高 `3,911 cycles`（`1.24%`），尽管 product-only 还逐 product 写 scratch；held full 则保留 accumulator 并最终写回。这说明在该 Ara 配置和真实 FastKS 形态下，完整 held baseline 的主要周期成本确实跟随 Barrett product/reduction 主链，而不是单独的 accumulator add/correction。

held full 相对 add-only 约为 `3.87×`，product-only 相对 add-only 约为 `3.92×`。这些比例支持 product/reduction 是当前最强剩余成本候选，但不是严格 stage 百分比：三个变体的寄存器活跃集合、store 数量和调度仍不同，不能做简单 cycle 相减或相加形成精确分解。

原始日志：[held-full](../../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/logs/real_fastks_controlled_20260718/run_held_full.log)、[product-only](../../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/logs/real_fastks_controlled_20260718/run_product_only.log)、[add-only](../../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/logs/real_fastks_controlled_20260718/run_add_only.log)。

## 8. 首轮矩阵后的决定

停止条件已满足：三组趋势稳定指向 product/reduction 是 held baseline 后的主要剩余成本候选。因此：

- 不再为该问题重复运行新的 `N=4096`；
- raw-product 变体暂不实现，除非后续反汇编发现 product-only/full 的对照仍有未解释差异；
- 下一步转入 product/reduction 小面积 RVV 候选、已有工作差异和 workload-level Amdahl 上界分析；
- held full 固定为后续硬件比较 baseline。
