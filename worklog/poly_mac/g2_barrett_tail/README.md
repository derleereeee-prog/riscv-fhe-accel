# G2 Barrett Tail 独立研究任务

本目录独立研究一个小面积 RVV-compatible 候选：

> 将 Barrett reduction 的 `qest*q → remainder → conditional correction` 尾段放入 lane-local datapath，减少中间 vector register materialization 和跨 VFU dependency。

候选名称：`G2 / Barrett tail fusion`

## 研究边界

必须覆盖：

- FastKS 的 vector×vector 输入形态；
- ModDown 的 vector×scalar 输入形态；
- 50/51/60-bit modulus；
- RVV `vl/vtype/vm/tail` 语义；
- correctness、Ara cycles、area/timing 和 workload-level Amdahl 上界。

明确不做：

- 完整 G3 Barrett fusion；
- hidden accumulator；
- `vbarrett.mac`；
- 大型 metadata cache 或 keyswitch accelerator；
- 在 correctness/插入点审计完成前直接跑大任务；
- 直接接入完整 OpenFHE 端到端。

## 固定软件 baseline

所有收益都以 Poly MAC 专题冻结的 held-full 为 baseline：

- Ara：`2_lanes_512`；
- FastKS：`N=256,digits=3,outTowers=10`；
- held-full：`314,627 HW cycles`，correctness SUCCESS；
- FastKS held：约 `20.48 cycles/product`；
- ModDown：`N=256,sizeQ=7`，约 `26.62 cycles/coefficient`；
- 真实 workload profile：FastKSCoreExt 约 `29.3%`，ModDown 约 `27.4%`。

## G2 目标语义

```text
G2(lo_ab, qest, q) = lo_ab - qest*q
                         → conditional correction
```

建议原型接口：

```text
vbarrett.cfg   q_state
vbarrett.tail  vd, vs1, vs2, vm
```

其中 `vs1=lo_ab`，`vs2=qest`，`q=q_state`，`vd` 输出最终 residue。

## 目录结构

| 文件 | 用途 |
|---|---|
| `SCHEDULE.md` | 独立任务计划、关卡和停止条件 |
| `BASELINE.md` | 固定 baseline、参数和对照口径 |
| `DECISION_GATES.md` | 进入 RTL、保留 G2、停止任务的判定规则 |
| `G2_SEMANTICS.md` | 指令语义、mask/tail、50/51/60-bit 定义 |
| `ARA_INSERTION_POINT_AUDIT.md` | Ara multiplier/VALU/VRF 插入点审计 |
| `SOFTWARE_REFERENCE.md` | scalar/RVV G2 reference 与 correctness 方案 |
| `RTL_PROTOTYPE_PLAN.md` | 最小 RTL 修改范围和验证矩阵 |
| `CYCLE_AREA_EVALUATION.md` | cycles、面积、时序、Amdahl 结果 |
| `INDEX.md` | 本子任务索引和状态 |

父专题中的所有结果仍以 `../INDEX.md` 和 `../SCHEDULE.md` 为准；本目录只维护 G2 专题的增量证据。
