# Layer 2 Operation Benchmark 任务记录

## 任务说明

### 目标
为 Layer 2（Operation 层）建立完整的 scalar vs RVV 对比 benchmark，
测量 OpenFHE 操作级别（EvalMult、EvalRotate、EvalAdd）的端到端 cycles。

### 背景
- Layer 1（Kernel）已完成：barrett(4.5cyc/e, ~7x)、poly_mac(5.8cyc/e, ~11x)、automorph 均有独立 benchmark
- Layer 2 的 bench_pmul/bench_rotate/bench_add 框架已存在，但只有一个版本，缺 scalar baseline
- Layer 3（neural-net 端到端）因 gem5 反复崩溃暂停

### 两个编译版本的设计

| 版本 | 目录 | OpenFHE 安装 | Barrett | NTT |
|------|------|-------------|---------|-----|
| scalar | `bin/small/` | `openfhe-install-clang18`（无补丁） | 标量 | OpenFHE 原生 |
| rvv | `bin/small_rvv/` | `openfhe-install`（有 link-time injection 补丁） | `barrett-rvv.o` | OpenFHE 原生* |

*注：NTT 的 TCHES 补丁需要改 OpenFHE 源码并重编译，当前两个版本均用 OpenFHE 原生 NTT。
这样做的好处是两个版本的 NTT 相同，差异只来自 Barrett 模乘，结论更干净。

### 测量参数
- RING_DIM=4096, BATCH_SIZE=64, SCALE_MOD=50（满足 RVV 激活条件 msb≈50，n7=55<64）
- 每个操作 5 次测量取平均，用 rdcycle CSR
- Metric: 绝对 cycles，以及 scalar/rvv 加速比

### 预期结果
- EvalAdd：两版本接近（加法本身不涉及模乘）
- EvalMult：RVV 因 Barrett 加速，预期 1.5x~3x（模乘只占 EvalMult 的一部分，NTT 仍是瓶颈）
- EvalRotate：类似 EvalMult，rotation keyswitch 内有大量模乘

---

## 修改记录

### 2026-05-22 — 添加 bin/small_rvv/ 目标

**问题**：原 Makefile 只有 scalar 版本（openfhe-install-clang18），无 RVV 对照。

**修改**：
- 在 `Makefile` 中新增 `OPENFHE_RVV`、`BARRETT_RVV_OBJ` 变量
- 新增 `small_rvv` target，链接 `openfhe-install`（已打 barrett patch）+ `barrett-rvv.o`
- 新增 `run_scalar` / `run_rvv` gem5 运行目标

---

## 结果记录（2026-05-22）

参数：RING_DIM=4096, BATCH_SIZE=64, SCALE_MOD=50, gem5 VLEN=512, 5次平均

| 操作 | scalar cycles | rvv cycles | 加速比 | 说明 |
|------|-------------|-----------|--------|------|
| EvalMult(ct,pt) | 5,043,490 | 1,966,261 | **2.56x** | NTT+点乘+INTT+relinearize |
| EvalRotate | 13,536,309 | 11,326,905 | **1.20x** | automorph+keyswitch |

### 分析

**EvalMult 2.56x**：合理。EvalMult 内部 = NTT + 点乘(Barrett) + INTT + keyswitch。
Barrett 向量化直接命中点乘热点，NTT 仍是标量（两版本相同），所以加速比在整体操作层面被稀释但仍显著。

**EvalRotate 1.20x**：偏低，原因明确：
- EvalRotate 内部 = AutomorphismTransform + keyswitch
- AutomorphismTransform（下标置换）**未接入 RVV**，仍走 OpenFHE 原生标量循环
- keyswitch 内有 Barrett，RVV 在那里有效，但 automorph 是主要瓶颈（之前 profile 显示 automorph 占 EvalRotate 约 69%）
- 如果 automorph 也接入 RVV，EvalRotate 预期可达 3x~5x

### 下一步建议
- 将 `automorph_rvv` 以 patch 形式接入 OpenFHE 的 `poly-impl.h`，
  方式与 Barrett 完全对称（link-time injection），重测 EvalRotate。
