# Poly MAC Research

本目录是独立的 Poly MAC 专题工作区。

本专题遵循项目级 RVV dataflow 检查原则：在考虑硬件扩展前，先检查跨迭代 accumulator/中间状态是否可以留在 vector register，减少重复 load/store。通用规则见 [`../../hardware_baseline/RVV_DATAFLOW_OPTIMIZATION_CHECKLIST.md`](../../hardware_baseline/RVV_DATAFLOW_OPTIMIZATION_CHECKLIST.md)；本专题的 held-acc 是该原则的已验证案例。

工作流边界：Ara 实验运行 bare-metal FHE-like direct kernel，不运行完整 OpenFHE。OpenFHE 只用于 host-side layout/mapping 一致性抽查；Ara cycle/correctness 结论以独立 direct kernel 为准。

## 【执行前必读】Ara 固定编译/仿真流程

本专题 current development 只通过 canonical runner：[run_active.sh](../../external_repos/ara/apps/fhe_fastks_direct/run_active.sh)。固定配置为 `2_lanes_512`；不使用 Ara README 的默认 toolchain 流程，不使用临时替代编译器/ABI。

current runner 支持：

```bash
external_repos/ara/apps/fhe_fastks_direct/run_active.sh --check
external_repos/ara/apps/fhe_fastks_direct/run_active.sh --build --run --run-id <id>
```

大任务不设置 timeout。完整口径和环境修复见上面的复现文档。

- 主计划：[SCHEDULE.md](plans/SCHEDULE.md)
- 专题主索引：[INDEX.md](INDEX.md)
- 当前冻结上下文：[BASELINE_CONTEXT.md](../../archives/phase/2026-07-13_to_07-18/poly_mac/experiment/BASELINE_CONTEXT.md)
- 后续计划和 active 子任务只放在 `worklog/poly_mac/`；冻结 evidence 统一归档于 `archives/phase/2026-07-13_to_07-18/poly_mac/experiment/`。

专题边界：RVV-based、lane-local、非大面积扩展。当前只做定义、文献、成本拆解和候选比较，尚未开始 ISA/RTL 实现。
