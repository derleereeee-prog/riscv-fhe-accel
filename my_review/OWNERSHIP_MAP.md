# 项目所有权地图

> 这是认知回收的工作文档，不是对能力的评价。表中的颜色是根据仓库现有证据做的**初始估计**，必须通过本人讲解、修改和实验重新确认。

## 颜色定义

| 状态 | 含义 |
| --- | --- |
| 绿色 | 能脱离 AI 解释职责、接口和关键假设，独立修改，并用测试验证 |
| 黄色 | 能描述大致作用和局部实现，但修改或解释性能/正确性仍不可靠 |
| 红色 | 代码能运行或已有报告，但尚不能说明为什么这样设计、如何定位错误 |

## 主数据流

```text
CKKS benchmark
  bench_pmul ──> EvalMult(ct, pt)
  bench_rotate -> EvalRotate(ct, 1)
  bench_add ───> EvalAdd(ct, ct)
       │
       └─> OpenFHE DCRTPoly / NativePoly
             ├─ SetFormat: NTT / INTT
             ├─ ModMul / Barrett
             ├─ Automorphism
             ├─ KeySwitch
             │    ├─ digit decomposition + UP basis switch
             │    ├─ key inner product + accumulation
             │    └─ DOWN / ApproxModDown
             └─ ModAdd / ModSub
       │
       └─ rdcycle -> gem5 model -> cycles
```

TFHE 是另一条数据流，不能与 CKKS 的 `EvalRotate` 直接混称：

```text
TFHE benchmark -> NTT / modular multiply / signed decomposition /
                 blind-rotate or keyswitch -> rdcycle
```

## 模块清单（初始状态）

| 模块 | 功能与输入输出 | 依赖 / 核心算法 | 测试与证据 | 初始状态 | 尚未回答的问题 |
| --- | --- | --- | --- | --- | --- |
| `benchmark/common.h` | 用 `RING_DIM/BATCH_SIZE/SCALE_MOD` 建 CKKS context；输出 key/context | OpenFHE 参数和 `rdcycle` | `bench_*` 的共同入口 | 黄色 | 每个参数如何影响模数链、RVV 激活和测量成本？ |
| `benchmark/bench_pmul.cpp` | CKKS `EvalMult(ct, pt)`，输出平均 cycles | NTT、点乘、relinearization/keyswitch | warmup + 5 次平均 + decrypt 尝试 | 黄色 | 结果中哪些阶段真正不同于 scalar？ |
| `benchmark/bench_rotate.cpp` | CKKS `EvalRotate(ct,1)`，输出平均 cycles | automorphism + keyswitch + NTT/基变换 | warmup + 5 次平均 | 黄色 | `Other` 的准确构成和当前占比是什么？ |
| `benchmark/bench_add.cpp` | CKKS `EvalAdd(ct,ct)` | elementwise modular add/sub | 10 次平均；适合作为自动向量化对照 | 黄色 | 结果是否只证明编译器已覆盖平凡循环？ |
| `pmul/barrett_rvv.c` | `uint64` 向量模乘；输入数组和模数/预计算量，输出数组 | Barrett/Shoup、高位乘和 correction | `pmul/bench_barrett.c`；需看反汇编 | 黄色 | 每个参数的数学不变量是什么？边界修正最多几次？ |
| `pmul/barrett_scalar_rvv.c` | 向量×标量 Barrett，主要服务 ModDown | `vmulhu.vx` + quotient/correction | standalone + EvalRotate profile | 红色 | 它被 OpenFHE 哪个确切调用点触发？与旧标量路径如何公平对比？ |
| `pmul/modadd_rvv.c` | 向量 ModAdd/ModSub | mask + 加减 + correction | `bench_add`、集成 benchmark | 黄色 | tail/mask、别名和输出缓冲区约束是什么？ |
| `ntt/ntt-rvv.cpp` | 多项式 coefficient/evaluation format 转换 | Korn-Lambiotte/Pease 风格 NTT（复用工作） | `ntt/test.cpp`、`bench_ntt_ref`、集成测量 | 红色 | 输入布局、root/modulus 假设、为何选择该算法，能否独立讲清？ |
| `automorph/automorph_precomp_rvv.c` | 按预计算索引把 evaluation-domain 多项式重排 | indexed gather / 顺序写 | `automorph/bench_automorph.c`、集成 EvalRotate | 黄色 | `k`、预计算表和 OpenFHE 的 automorphism 语义如何对应？ |
| `decomp/switch_crt_basis_rvv.c` | Q/P 之间的近似 CRT basis switch | RNS、Barrett 类模运算 | 独立/keyswitch profile；override 集成 | 红色 | UP 与 DOWN 的输入输出基、误差/正确性条件是什么？ |
| `decomp/dcrtpoly_approx_switch_rvv_override.cpp` | 将 OpenFHE 模板调用接到 RVV 实现 | 显式实例化和 link-time override | 最终 ELF/符号检查 + EvalRotate | 红色 | 哪个符号覆盖哪个库实现？如何证明运行时确实走 RVV？ |
| `decomp/keyswitch_prof_override.cpp` | 对 keyswitch 阶段插桩并计 cycle | `EvalKeySwitchPrecomputeCore` / `EvalFastKeySwitchCoreExt` | `bench_ks_profile` | 红色 | profile 计数是否覆盖完整调用，是否有重复计数或未计入框架开销？ |
| `decomp/signed_decomp_rvv*` | TFHE signed digit decomposition | gadget decomposition，raw `uint64` kernel + C++ wrapper | `bench_signed_decomp`、TFHE core | 黄色 | signed digit 的范围、舍入和第一个 digit 丢弃规则是什么？ |
| `benchmark/bench_matvec_load.cpp` | 只在 gem5 测量已准备好的 BSGS MatVec | rotations + EvalMult + Add；setup 在 host | `MATVEC_SPLIT.md`、scalar/RVV targets | 红色 | 数据文件如何生成、序列化假设是什么；计时边界是否回答目标问题？ |
| `gem5-model/main.py` | 运行 RISC-V ELF 并提供 RVV/VLEN/CPU 模型 | gem5 O3、rdcycle、内存配置 | 各 benchmark logs | 红色 | 模拟器周期模型哪些可相信，哪些不能外推到真实硬件？ |
| `external_repos/ara` / `hardware_baseline` | 后续 RVV/ARA bring-up 与硬件候选验证 | RTL/simulation/toolchain | bring-up 文档和 logs | 红色 | 当前是否已完成未修改 Ara baseline；ISA 扩展的收益链是否闭合？ |
| `research/poly_mac` | 记录 FastKS/poly-MAC 候选与 RTL 前审计 | profiling、cycle upper bound、接口设计 | 研究文档 | 红色 | Candidate A 是否由实测暴露，而不是由局部指令计数推断？ |

## 优先顺序

1. 先接管 `common.h → bench_rotate → keyswitch profile`，因为它连接参数、主 benchmark、热点解释和硬件动机。
2. 再接管 `barrett_rvv`、`automorph_precomp_rvv`、`switch_crt_basis` 三个已注入 kernel，并为每个写出输入域/输出域/不变量。
3. 单独复习 NTT 的来源和边界：它是项目依赖的重要路径，但不能把复用的 Rodrigues 实现误认成自己的贡献。
4. 最后再处理 MatVec、TFHE、Ara/ISA；它们依赖前面的数据流理解。

## 每个模块转绿的证据

模块只有在完成以下四项后才可标绿：

1. 不看 AI，口头说明输入、输出、循环不变量和失败模式。
2. 自己改一个小参数或边界条件，并预测结果。
3. 运行一个正确性测试和一个能暴露逻辑错误的测试。
4. 用 `llvm-objdump`/符号信息或 profile 证明测到的是目标实现，而不是错误链接或污染基线。

## 当前冻结项

在主数据流中仍有红色模块前，不新增 ISA 指令、RTL 或主要 FHE 功能。可以做理解性实验、反汇编、profile 重跑和小模块重写。

