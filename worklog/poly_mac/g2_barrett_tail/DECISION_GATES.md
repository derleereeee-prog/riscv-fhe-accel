# G2 决策关卡

最后更新：2026-07-23

## Gate 1：语义关

必须满足：

- scalar G2 与现有 generalized Barrett 完全一致；
- 50/51/60-bit 边界和随机样例通过；
- FastKS vector×vector、ModDown vector×scalar 可以统一解释；
- mask/tail/vl 语义明确。

不满足则停止 RTL，先修正算法/接口。

## Gate 2：硬件可行性关

必须确认：

- 可复用 Ara 现有 multiplier/VALU/lane；
- 不需要大面积独立 modular multiplier；
- q-state 和控制状态有限；
- FastKS 与 ModDown 共享主要 datapath；
- context-save 和 ordering 语义可定义。

不满足则停止 G2，保留 held-full 软件 baseline。

## Gate 3：周期关

必须在 FastKS 和 ModDown 至少一个真实 Ara kernel 上看到稳定收益，并且收益不能由普通 RVV software scheduling 继续消除。

若只减少静态指令但 cycles 不变，不进入 G3。

## Gate 4：面积/时序关

必须完成：

- 新增寄存器和 datapath 规模；
- critical path；
- timing/area 对比；
- 与 G3 上界比较。

没有 area/timing 证据，不称为“小面积扩展”。

## Gate 5：workload 决策关

使用 FastKSCoreExt `29.3%`、ModDown `27.4%` profile 做 Amdahl 分析：

- 若 direct kernel 有收益但 workload-level 收益不足，停止扩展；
- 若 FastKS/ModDown 都有可复用收益且面积可接受，保留 G2；
- 只有 G2 明确不足且 G3 有充分上界，才考虑 G3。
