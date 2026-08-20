# 项目总计划

日期：2026-07-13

这份文档只做一件事：

> 用最简单的话记录我们现在整个项目的总目标、当前阶段，以及接下来要做什么。

不展开具体实现，不展开具体技术问题。  
后面如果有新任务，或者某一项完成了，就更新这份文档。

## 【最高优先级】Ara 实验固定流程

所有 Ara/FHE 实验必须遵守项目自己的复现流程：[ARA2_FHE_BASELINE_REPRO.md](hardware_baseline/ARA2_FHE_BASELINE_REPRO.md)。不按 `external_repos/ara/README.md` 的默认 toolchain 流程执行，也不擅自替换编译器或 ABI。

固定口径：`config=2_lanes_512`；先在 `external_repos/ara/apps` 单独编译 ELF，再在 `external_repos/ara/hardware` 单独启动 Verilator；编译器使用 `clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu`，配套 `llvm-objdump/llvm-strip` 使用 `/usr/lib/llvm-18/bin/`，仿真使用 `VERILATOR_ROOT=/tmp/verilator-root` 和 `veril_path=/usr/bin`。编译未成功、ELF 未确认更新前，不得启动仿真；大任务不设置 timeout。

## RVV 通用优化原则

所有 RVV/FHE kernel 在考虑 RTL/ISA 扩展前，先检查是否存在“跨迭代状态寄存器驻留”：把可复用的 accumulator/中间向量留在 vector register，减少重复 load/store、参数 broadcast 和调用边界。完整检查清单见 [`hardware_baseline/RVV_DATAFLOW_OPTIMIZATION_CHECKLIST.md`](hardware_baseline/RVV_DATAFLOW_OPTIMIZATION_CHECKLIST.md)。Poly MAC held-acc 已验证该方法在 Ara 上可带来约 13.16% direct-kernel HW 收益；后续 NTT、keyswitch、MatVec、ModDown 分析均默认先做这一检查。

Ara/OpenFHE 边界：Ara 只运行项目自定义的 bare-metal FHE-like direct kernel，使用 scalar oracle 做 correctness、Ara RTL 做 cycle；不把完整 OpenFHE 搬到 Ara。OpenFHE 仅用于必要的 host-side layout/mapping 抽查，不作为 Ara 主线的接入目标。

标准模板：

```bash
cd /home/derleere/NTT-RVV-project/external_repos/ara/apps
make bin/<app> config=2_lanes_512 \
  PYTHON=/home/derleere/NTT-RVV-project/.venv-ara/bin/python \
  RISCV_CC='clang --target=riscv64-linux-gnu --sysroot=/usr/riscv64-linux-gnu' \
  RISCV_OBJDUMP=/usr/lib/llvm-18/bin/llvm-objdump \
  RISCV_STRIP=/usr/lib/llvm-18/bin/llvm-strip

cd /home/derleere/NTT-RVV-project/external_repos/ara/hardware
VERILATOR_ROOT=/tmp/verilator-root app=<app> \
  make simv config=2_lanes_512 veril_path=/usr/bin
```

---

## 1. 总目标

我们的总目标是：

1. 先完成并整理当前基于 RVV 的 FHE 软件加速工作；
2. 在这个基础上，继续探索适合 FHE 的 RVV-based 硬件/ISA 扩展方向；
3. 最后形成一条完整的研究叙事：
   - 现在的软件已经做到什么；
   - 现有 RVV 硬件上还有哪些限制；
   - 如果做少量硬件扩展，可能带来什么收益。

---

## 2. 当前大阶段

我们现在处在第二阶段的中段：

> 不是直接设计新指令，  
> 而是先把“扩展前的 baseline”搞清楚。

也就是先回答：

- 现在的软件最好版本是什么；
- 现在的 gem5 baseline 是什么；
- 现在的 Ara2 baseline 是什么；
- 两边结果之间的关系应该怎么理解。

---

## 3. 当前重点

当前最重要的事情有三件：

1. 先按真实 workload 理清软件主线，而不是只盯微核；
2. 再把这些 workload 对应到 gem5 和 Ara2 的 baseline；
3. 最后再决定哪些地方值得做 RVV-based 硬件扩展。

当前确认的 workload 主线：

- CKKS MatVec
- EvalRotate
- EvalMult(ct, pt)
- EvalAdd
- TFHE gate bootstrap

这些 workload 和微核的关系是：

- MatVec = baby/giant rotations + ct×pt multiply + add
- EvalRotate = automorphism + keyswitch
- Keyswitch 再往下才会拆成 NTT / Barrett / CRT basis switch / moddown / data movement

也就是说：

> 微核不是研究目标本身，  
> 微核只是用来解释端到端 workload 为什么快、为什么慢。

---

## 4. 接下来的任务顺序

### 任务 A：按 workload 整理软件 baseline

目标：

- 把之前已经完成的软件工作按 workload 重新串起来；
- 明确 CKKS 主线到底是 MatVec / Rotate / Mult / Add 哪些；
- 明确 TFHE 主线对应哪些 benchmark；
- 不再只从 NTT / Barrett / automorph 这些微核角度看项目。

状态：

- 进行中

### 任务 B：整理硬件前 baseline

目标：

- 用 Ara2 建立未扩展 RVV 硬件 baseline；
- 不是只跑微核，而是尽量覆盖真实 workload 链条；
- 明确哪些 workload 已经能跑，哪些还需要先拆成可测入口。

状态：

- 进行中；Ara2 三层 benchmark 入口已补齐到可编译状态
- 2026-07-09：`fhe_evalrotate_like` 已在 Ara2 上以 `N=4096` 跑通，可作为 EvalRotate-like composite baseline
- 2026-07-09/10：已完成一批 Ara2 小任务结果，包括 Barrett、NTT butterfly、auto precomp、copy/layout、moddown、modadd、evaladd、signed decomposition、evalmult smoke、poly MAC smoke、FastKS inner smoke
- 当前未完成：`fhe_switch_crt_basis_direct` 已在 N=1/N=128 下通过，默认 N=1024 仍待验证；完整规模的 MatVec / TFHE bootstrap 仍不是当前 baseline
- 2026-07-10：原始大规模 `fhe_matvec_like` / `fhe_tfhe_bootstrap_like` 在 Verilator 中长时间无阶段输出，已改为默认轻量、可观测版本，并保留 `FHE_HEAVY` 宏用于恢复大规模版本
- 2026-07-10：轻量 `fhe_matvec_like` 和 `fhe_tfhe_bootstrap_like` 已跑通；它们可作为 workload-like smoke，不能等同于完整 OpenFHE workload
- 2026-07-13：SwitchCRT direct-port 在 Ara bare-metal 下改用静态 workspace 后，N=1 与 N=128 correctness 通过；原问题是动态 `malloc/free` workspace 路径，不是算法 mismatch

补充任务：

- 在不改 gem5 主线设定的前提下，尝试把 Ara2 的可调配置尽量向 gem5 当前设定靠拢；
- 观察结果会怎么变化；
- 明确哪些差异可以通过配置缩小，哪些差异属于两种模型本身的结构差异。
- 对当前关键 kernel 做最基本的 roofline / bound 分类：
  先判断它们更像是 compute-bound、memory-bound，还是 permutation/gather-bound，
  这样后面的 RVV-based extension 才有明确落点。

当前优先看的对象：

- MatVec
- EvalRotate
- EvalMult(ct, pt)
- TFHE gate bootstrap

Ara2 当前已补的三层入口：

- Workload 层：MatVec-like、TFHE bootstrap-like
- 复合算子层：EvalRotate-like、EvalMult(ct,pt)-like、EvalAdd-like
- Keyswitch / dataflow 层：copy/layout、FastKSCoreExt inner、ApproxModDown step、signed decomp、SwitchCRTBasis、poly MAC、modadd/modsub

当前把这些 workload 往下拆时重点看的内部部件：

- Keyswitch PrecomputeCore
- FastKeySwitchCoreExt
- ApproxModDown
- NTT
- Barrett
- Automorph / permutation / gather

### 任务 C：确定后续硬件方向

目标：

- 在 baseline 清楚之后，再决定后续优先研究哪一类扩展；
- 扩展对象要直接对应 workload 瓶颈，而不是只因为某个微核“看起来能改”。

状态：

- 候选方向已初步收敛，尚未开始实现扩展
- 当前优先候选：fused modular MAC、ApproxModDown modular chain
- 暂不把单独 automorphism/gather、简单 ModAdd 作为第一扩展目标

### 任务 D：逐项分析 Ara2 benchmark 结果

目标：

- 不只是列 cycle 数，而是一个测试一个测试地解释；
- 每个测试都对照：
  - Ara 输入程序到底测了什么；
  - Ara RTL 跑出来的结果是什么；
  - gem5 里有没有对应结果、对应关系是否合理；
  - 它在 CKKS / TFHE / keyswitch 结构里处于什么位置；
  - 它对应 RVV 硬件里的 arithmetic、memory、permutation 哪一类压力；
  - 最后判断它对后续 RVV-based extension 有没有启发。

状态：

- 进行中；从基础 arithmetic kernel 开始，逐项推进到 data movement、keyswitch component 和 workload-like。
- 2026-07-10：测试 1 `fhe_barrett` 已完成分析，报告见 `report/hardware_analysis/REPORT_2026-07_ARA2_BENCH_ANALYSIS_BARRETT.md`。
- 2026-07-10：测试 2 `fhe_ntt_bfly` 已完成分析，报告见 `report/hardware_analysis/REPORT_2026-07_ARA2_BENCH_ANALYSIS_NTT_BFLY.md`。
- 2026-07-10：测试 3 `fhe_auto_precomp` 已完成分析，报告见 `report/hardware_analysis/REPORT_2026-07_ARA2_BENCH_ANALYSIS_AUTO_PRECOMP.md`。
- 2026-07-10：测试 4 `fhe_copy_layout` 已完成分析，报告见 `report/hardware_analysis/REPORT_2026-07_ARA2_BENCH_ANALYSIS_COPY_LAYOUT.md`。
- 2026-07-10：测试 5 `fhe_moddown_step` 已完成分析，报告见 `report/hardware_analysis/REPORT_2026-07_ARA2_BENCH_ANALYSIS_MODDOWN_STEP.md`。
- 2026-07-10：测试 6 `fhe_modadd_direct` 已完成分析，报告见 `report/hardware_analysis/REPORT_2026-07_ARA2_BENCH_ANALYSIS_MODADD_DIRECT.md`。
- 2026-07-10：测试 7 `fhe_evaladd_like` 已完成分析，报告见 `report/hardware_analysis/REPORT_2026-07_ARA2_BENCH_ANALYSIS_EVALADD_LIKE.md`。
- 2026-07-10：测试 8 `fhe_signed_decomp_direct` 已完成分析，报告见 `report/hardware_analysis/REPORT_2026-07_ARA2_BENCH_ANALYSIS_SIGNED_DECOMP_DIRECT.md`。
- 2026-07-10：测试 9 `fhe_fastks_inner` 已完成分析，报告见 `report/hardware_analysis/REPORT_2026-07_ARA2_BENCH_ANALYSIS_FASTKS_INNER.md`。
- 2026-07-10：测试 10 `fhe_poly_mac_direct` 已完成分析，报告见 `report/hardware_analysis/REPORT_2026-07_ARA2_BENCH_ANALYSIS_POLY_MAC_DIRECT.md`。
- 2026-07-10：测试 11 `fhe_evalmult_pt_like` 已完成分析，报告见 `report/hardware_analysis/REPORT_2026-07_ARA2_BENCH_ANALYSIS_EVALMULT_PT_LIKE.md`。
- 2026-07-10：测试 12 `fhe_evalrotate_like` 已完成分析，报告见 `report/hardware_analysis/REPORT_2026-07_ARA2_BENCH_ANALYSIS_EVALROTATE_LIKE.md`。
- 2026-07-10：已完成 12 个 Ara2 benchmark 的总览收敛分析，报告见 `report/hardware_analysis/REPORT_2026-07_ARA2_BENCH_SYNTHESIS_AND_EXTENSION_CANDIDATES.md`。
- 2026-07-10：补跑 workload-like 层：`fhe_matvec_like` 和 `fhe_tfhe_bootstrap_like` 已跑通；SwitchCRT 当时仍失败，后续已通过静态 workspace 修复。报告见 `report/hardware_analysis/MATVEC_TFHE_WORKLOAD_LIKE.md`。
- 2026-07-11：发现 `fhe_ntt_bfly` 只能作为 butterfly sanity check，不能代表完整 NTT；随后新增的 `fhe_ntt_full` 虽然能跑通 full DIT/GS smoke，但不是 gem5/software 的 KL/Pease 同算法实现，因此不能作为有效 baseline。记录见 `report/hardware_analysis/FULL_NTT_INVALID_ATTEMPT.md`。后续正确任务是移植 `ntt_korn_lambiote_vector` / `intt_pease_vector_mulh` 到 Ara。
- 2026-07-11：已新增 `fhe_ntt_kl_pease`，把软件侧 KL/Pease NTT 的 forward/inverse 结构移植到 Ara bare-metal。当前 `N=64/256` small-q smoke 已跑通，报告见 `report/hardware_analysis/NTT_KL_PEASE_ARA_BASELINE.md`。后续需要扩大到 N=1024，并处理真实 OpenFHE twiddle/modulus。当前 scalar 口径是 app 内手写 scalar reference，不是 no-V 单独编译 binary。
- 2026-07-12：已完成 KL/Pease NTT 的 gem5 sensitivity。`simd_ldst=8 -> 1` 在 N=4096 上使 NTT RVV cycles 约增加 1.88x，说明 gem5 的抽象 vector memory 资源会放大 speedup；但收紧后仍明显快于 Ara，说明 gap 还来自 Ara 的 VLSU/VRF/MASKU/提交和依赖路径。记录见 `report/hardware_analysis/GEM5_ARA_PARAMETER_GAP_RESEARCH.md`。
- 2026-07-13：Ara KL/Pease N=1024 small-q correctness、Poly MAC diags=1/4/16、ModDown sizeQ=1/3/7 均已通过；这些核心 smoke 不再是主线阻塞项。

### 任务 E：系统分析 gem5 / Ara speedup gap

目标：

- 解释为什么不同 workload 在 gem5 和 Ara 上的 speedup 差异不同；
- 区分 compute、unit-stride memory、indexed/strided/gather、scratch/state spill、ModDown chain、NTT stage/layout 等因素；
- 明确哪些差异来自 gem5 参数，哪些属于 gem5 没有建模的 Ara RTL 结构；
- 将 gap 分析连接回 CKKS EvalRotate、MatVec、EvalMult 和 TFHE workload，而不是停留在微核层。

状态：

- 进行中，第一轮证据链已基本完成，下一步是整理成最终 gap 结论，而不是继续无目的补 benchmark
- 已有证据：Barrett 平台 gap、Automorph `simd_ldst` sensitivity、KL/Pease NTT sensitivity、Ara unit-stride/indexed/scratch/ModDown 对照
- 当前阶段结论：compute gap 主要影响绝对 cycles；memory/layout/dataflow gap 更容易改变 scalar→RVV speedup
- 只保留必要的针对性实验：SwitchCRT 默认 N=1024、NTT 真实 OpenFHE 参数；其余拆分实验作为可选增强证据

### 任务 F：补充关键实验，冻结可比 baseline

目标：

- 用最少的新增实验验证当前 gap 解释；
- 把 Ara 和 gem5 的 scalar / RVV 口径、N、模数、重复次数、硬件窗口统一记录；
- 对关键结果给出 compute-bound、memory-bound、permutation/gather-bound 或 dependency-bound 判断。

优先顺序：

1. Ara KL/Pease N=1024 small-q correctness：已完成；inverse Stage A quotient 已修复
2. Poly MAC `N=256,diags=1/4/16`：已完成；modular MAC dataflow 成本随 diagonal 近似线性增长
3. ModDown `N=256,sizeQ=1/3/7`：已完成；成本随 tower 数量近似线性增长
4. SwitchCRT：N=1/N=128 correctness 已完成；默认 N=1024 仍待验证
5. 必要时补 Ara 的 VLSU/VRF/slide-gather 计数或波形级证据；这属于 gap 增强项，不是当前 baseline 阻塞项

- 2026-07-12：曾对 `poly_mac_direct(N=1024,diags=16)` 和 `moddown_step(N=1024,sizeQ=3)` 人为设置 180/120 秒上限并停止；这不是任务本身的 timeout 结论。后续大任务不设置 timeout，拆分实验与完整 workload 并行进行。详细记录见 `report/hardware_baseline/BASELINE_SPLIT_EXPERIMENTS_20260712.md`。
- 2026-07-13：`fhe_switch_crt_basis_direct` 的 `N=1,sizeQ=1,sizeP=1` 与原失败规模 `N=128,sizeQ=3,sizeP=2` 均在静态 workspace 下 `SUCCESS`。根因是 Ara bare-metal 动态 `malloc/free` workspace 路径；修复已接入 app，待验证默认 `N=1024`。详细记录见 `report/hardware_baseline/SWITCH_CRT_BASIS_DEBUG_20260713.md`。
- 2026-07-13：Poly MAC `N=256,diags=1/4/16,reps=1` 三个点均 `SUCCESS`；RVV HW cycles 约按 diagonal 数量线性增长，未发现 correctness failure。详细记录见 `report/hardware_baseline/BASELINE_SPLIT_EXPERIMENTS_20260712.md`。
- 2026-07-14：真实形态 FastKS-direct `N=4096,digits=3,sizeQ=7,sizeP=3,towers=10` 的 per-digit writeback 与 held-acc 均 `SUCCESS`；观测 Ara HW cycles 从 `5,740,111` 降至 `5,014,890`（12.63%）。复核发现该数字包含 dataflow reuse 与计时区内 reduction 参数计算次数 30→10 的合并收益，需统一预计算参数后重跑，暂不作为纯 held-acc 收益。结果见 `research/poly_mac/FASTKS_DIRECT_RESULTS_20260714.md`。
- 2026-07-17：按项目固定流程完成 FastKS-direct metadata 公平复跑 `N=256,digits=3,towers=10`；baseline/held 均 correctness SUCCESS，Ara HW `362,321→314,627`，净降幅 `13.1635%`。另以 `N=1,sizeQ=7,sizeQl=5,sizeP=3` 完成 Ara mapping smoke，并在真实 OpenFHE level-changing case (`sizeQ=7,sizeQl=6,sizeQlP=9`) 完成全系数 raw-pointer scalar probe，均 SUCCESS。gem5/OpenFHE 的 60-bit RVV 路径不作为当前主线；Ara direct kernel 已独立覆盖 60-bit 输入。OpenFHE 注入降级为可选项，不再重复公平 N=4096，旧 LLVM compatibility/系统 Clang 替代结果仍作废。
- 2026-07-18：gem5 现有 `bench_poly_mac` 已接入 held-acc/tower-outer，并按项目固定流程完成单点 `N=4096,K=64,q≈50bit` 对照；per-diagonal `1,507,466` cycles，held-acc `394,461` cycles，correctness 均 OK，下降 `73.8%`。该结果仅作为 gem5 kernel-level dataflow 证据，不能直接替代 Ara 周期数或完整 OpenFHE 端到端结论。详见 `research/poly_mac/GEM5_HELD_ACC_RESULTS_20260718.md`。
- 2026-07-18：完成 gem5/Ara dataflow 静态与统计核对：两条路径算术工作量相同，vector memory 指令由 `256→67`，理论减少 `73.83%`；独立 gem5 stats 的 load/store 总数与静态计数按 2 倍内部操作口径一致。因此该 gem5 case 的 3.82×收益主要来自重复 vector memory/dataflow 消除，但不能直接外推为 Ara 收益。详见 `research/poly_mac/GEM5_ARA_DATAFLOW_RECONCILIATION_20260718.md`。
- 2026-07-13：NTT `N=1024` 修复 inverse Pease Stage A 的 Shoup quotient 输入后 `SUCCESS`；ModDown `N=256,sizeQ=1/3/7` 全部 `SUCCESS`，cycles 近似随 sizeQ 线性增长。结果见 `hardware_baseline/logs/ntt_fix_moddown_20260713_194527/`。

完成标准：

- 有一张 gem5/Ara baseline 对照表；
- 有一张 gap 来源与证据映射表；
- 每个扩展候选都有至少一个 leaf kernel、一个 composite/workload-like 证据和一个限制说明。

### 任务 G：开展相关文献与已有硬件工作的调研

目标：

- 确认 FHE/CKKS/TFHE 中 keyswitch、NTT、ModDown、automorphism 和 modular MAC 的真实瓶颈；
- 调研 RVV、向量密码/同态加密加速器、NTT 专用数据通路、模乘/模约减融合、gather/layout 支持等已有工作；
- 区分已有工作解决的是算法、软件布局、专用 accelerator，还是 RVV/ISA 层扩展；
- 找到当前工作的明确差异点：未扩展 RVV Ara baseline + gem5 参数 sensitivity + workload-driven extension candidate。

调研产出：

- 文献表：论文、年份、平台、workload、核心机制、是否公开 RTL/代码
- 主题综述：NTT / keyswitch / modular arithmetic / data movement / RVV
- 差异矩阵：已有工作 vs 本项目
- 由文献反向检查当前两个候选扩展是否已有充分先例，以及我们应强调的创新边界

状态：

- 未开始；应与任务 E、F 并行，但先完成 gap 术语和实验口径，再整理检索关键词

---

## 5. 当前原则

接下来做事遵守这几个原则：

1. 先把 baseline 讲清楚，再谈扩展；
2. 先做最核心、最必要的任务，不到处发散；
3. 新任务和完成项都统一更新到这份文档；
4. 这份文档只保留主线，不写细节。

5. 任何确定性结论或判断都必须进行辩证性检查：从数据趋势、替代解释、对照实验和适用范围多个角度论证，确认结论能够说服自己后再写入报告或汇报。

---

## 6. 当前状态总结

一句话总结现在的阶段：

> 我们正在从“已经完成的软件加速工作”过渡到“面向后续硬件扩展的 baseline 整理阶段”。

当前新增关注点：

> baseline 和 gap 证据已经基本收敛。下一阶段应转向文献定位，并在 fused modular MAC 与 ApproxModDown modular chain 之间确定一个硬件扩展主线。

当前独立专题：

> Poly MAC 专题已于 2026-07-13 建立。后续围绕 Poly MAC 的定义、文献、成本拆解和 RVV-based 小面积扩展候选，统一记录在 `research/poly_mac/`；本专题以当前 baseline 为冻结上下文，不重新改写其他任务状态。
