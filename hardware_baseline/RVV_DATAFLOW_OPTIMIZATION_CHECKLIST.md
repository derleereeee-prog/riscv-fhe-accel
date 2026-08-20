# RVV Dataflow 优化检查清单

最后更新：2026-07-17

## 核心原则

对每个 RVV kernel，先检查跨迭代复用的状态是否被不必要地写回内存：

```text
原始：load state → compute → store state → 下一次迭代再 load
优化：load state → 多次 compute（state 保持在 vector register）→ 一次 store
```

这是一种通用的软件 dataflow / loop-order 优化，不是 Poly MAC 或专用硬件的特例。目标是减少重复的 accumulator load/store、参数 broadcast 和 kernel 调用边界成本；它优先于设计新的 accumulator 状态或专用 SRAM。

## 适用条件

发现以下条件同时成立时，应优先尝试该方法：

1. 外层迭代反复更新同一 accumulator 或中间向量；
2. 输入可以按另一维重排或分块；
3. 重排不会改变 reduction 顺序、modular correction 语义或 evaluation-key 映射；
4. 活跃向量数量在 RVV register budget 内，不产生 spill。

## 每次复用前必须核对

- loop interchange 后是否仍覆盖完全相同的输入和输出元素；
- accumulator、`q/mu/shift`、共享系数是否真的留在 vector register；
- 反汇编中是否消除了预期 load/store，而不是发生 vector spill；
- 是否引入更高 register pressure、`vsetvli`、尾处理或更差的地址访问；
- baseline 和优化版本是否使用相同算法、输入、metadata、编译参数和计时边界；
- correctness 是否经过 scalar oracle，尤其是 modular reduction、carry、level/tower mapping；
- cycle 收益只能先归因于整体 dataflow reuse，不能仅凭 cycle 变化断言 VRF 或 memory 是唯一瓶颈。

## 已验证案例：FastKS-direct held-acc

原始 per-digit writeback 每个 diagonal 都 load/store 两路 accumulator；held-acc/tower-outer 将 accumulator 保持在 vector register，处理多个 digit 后统一写回。统一预计算 reduction metadata 后，`N=256,digits=3,towers=10` 的 Ara HW cycles 为：

```text
baseline  362,321
held      314,627     (-13.1635%)
```

两者均 correctness `SUCCESS`。这个案例证明该检查应成为所有 RVV/FHE kernel 的常规步骤，但不证明所有收益都来自 VRF，也不等价于完整 workload 的端到端加速。

## 项目执行规则

在提出 RTL/ISA 扩展前，先完成 baseline 的 loop/dataflow 图、可复用状态分析、RVV loop interchange/blocking 对照、correctness/反汇编/cycle 三类证据。只有软件无法消除的剩余 dependency，才进入小面积 RVV-compatible 硬件候选评估。
