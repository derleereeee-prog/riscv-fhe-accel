# ISA / 硬件前的理解闸门

只有完成并能口头回答以下问题，才允许继续扩大 ISA 或 RTL 工作。回答应引用代码、反汇编或实验输出；“报告里写了”不算充分证据。

## A. 系统目的

1. 当前主线究竟是 CKKS、TFHE，还是两者并行？每条路径的输入和输出是什么？
2. 项目当前真正优化的是哪些 primitive？哪些只是复用的外部实现？
3. 为什么 `EvalAdd`、`EvalMult`、`EvalRotate` 不能用同一个加速比解释？

## B. 数据与控制流

1. `bench_rotate.cpp` 的 warmup、计时区间和 decrypt 分别有什么作用？
2. `EvalRotate` 中 automorphism、keyswitch、NTT/INTT、basis switch 的先后关系是什么？
3. keyswitch 的 digit decomposition、UP、密钥内积、DOWN 各自改变了什么数据表示？
4. 一个 RVV kernel 的数组元素对应哪个多项式、哪个 RNS limb、哪个 domain？

## C. 关键决策

1. Barrett/Shoup 的输入假设是什么，`vmulhu`、quotient estimate 和 correction 如何共同得到模结果？
2. automorphism 为什么需要预计算索引；它的瓶颈是算术还是地址生成/访存？
3. NTT 采用的布局和 butterfly 变体是什么；为什么它不能简单等同于本项目原创？
4. 为什么 `dcrtBits`/模数位宽会决定某些 RVV 路径是否激活？

## D. 验证与性能

1. 正确性 oracle 是什么；随机测试是否覆盖边界、tail、mask、最大模数和别名？
2. 纯标量、自动向量化、手写 RVV 三种基线分别回答什么问题？
3. 一个集成 benchmark 如何证明链接到的是 RVV override，而不是仍在运行库中的实现？
4. profile 中的 Accounted 和 Other 如何定义；旧的“估算占比”哪些必须重跑？
5. gem5 的 cycles、cache、VLEN 和 microarchitecture 能支持哪些结论，不能支持哪些 PPA 结论？

## E. ISA 论证模板

填写完成后再讨论指令：

```text
实测瓶颈：
证据（benchmark/profile/反汇编）：
软件当前操作序列：
候选指令语义：
输入、输出、隐式状态：
为什么现有 RVV 不足：
正确性 oracle 与 RTL 验证：
软件调用点：
预期收益上限：
面积/功耗评估方法：
不值得硬件化的替代解释：
```

当前闸门结论：**未通过**。在 `OWNERSHIP_MAP.md` 的主数据流红色模块下降、并完成一次独立小模块重写和破坏性测试前，不进入新的 ISA/RTL 实现。

