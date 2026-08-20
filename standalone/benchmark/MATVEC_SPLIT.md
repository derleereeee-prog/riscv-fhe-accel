# MatVec 拆分基准：KeyGen 在主机、计算在 gem5

**日期：2026-06-05**

## 动机

`bench_matvec` 端到端在 gem5 里跑不动，瓶颈是 `EvalMultKeyGen` + `EvalRotateKeyGen`
（14 个旋转密钥）中的 Gaussian 噪声采样——在 gem5 时序仿真下需要数小时甚至数天。

但 **KeyGen 不是我们的研究目标**，我们只关心 MatVec 同态计算的周期数。
参考 Rodrigues（TCHES 2025）的做法：他们的 standalone NTT 测试也只包含被测内核，
把 setup 排除在计时窗口外。我们更进一步——把 KeyGen 完全移出 gem5。

这就是标准的 FHE client-server 拆分：
- **客户端（主机，快）**：GenContext + KeyGen + Encrypt → 序列化到磁盘
- **服务端（gem5，被测）**：反序列化 → 只计时 BSGS MatVec 同态运算

## 文件

| 文件 | 角色 | 运行环境 |
|------|------|---------|
| `gen_matvec_data.cpp` | Phase 1：KeyGen + 加密 + 序列化 | 主机（qemu / 原生 x86）|
| `bench_matvec_load.cpp` | Phase 2：反序列化 + 计时 MatVec | gem5 |

被测 BSGS 内核与原 `bench_matvec.cpp` 完全相同，只是 setup 从"进程内生成"
改为"从磁盘加载"。序列化的产物：`cc.bin`（上下文）、`mult.bin`（重线性化密钥）、
`rot.bin`（旋转密钥）、`ct.bin`（加密输入）。明文对角线在 load 程序里就地重编码
（cheap、确定性、无 Gaussian），放在计时窗口外。

## 工作流

```bash
cd benchmark

# Phase 1 — 在主机上生成密钥与密文（不进 gem5）
make gen_scalar_matvec     # -> matvec_data_scalar/
make gen_rvv_matvec        # -> matvec_data_rvv/

# Phase 2 — 在 gem5 里只计时 MatVec 计算
make run_scalar_matvec_load   # scalar 基线
make run_rvv_matvec_load      # RVV 版本
```

scalar 与 RVV 各自生成自己的数据集，避免跨构建（openfhe-install-clang18 vs
openfhe-install）序列化兼容性问题。两组数据虽因随机 KeyGen 而不同，但计算结构相同，
周期数可比。

## 运行 Phase 1 的前置条件

`gen_matvec_data` 是 RISC-V 静态二进制，要在本机（x86 WSL2）跑需要其一：

1. **qemu-user**（推荐，改动最小）：
   ```bash
   sudo apt install qemu-user-static
   ```
   之后 `make gen_*` 用 `qemu-riscv64-static` 跑，功能仿真分钟级完成。
   序列化是 RISC-V→RISC-V，零兼容问题。

2. **原生 x86 OpenFHE**：编译一份 x86 OpenFHE（一次性 ~15min），
   把 gen 程序按 x86 重新构建后原生运行。跨架构序列化（x86→RISC-V）
   在同 MATHBACKEND=4、同 OpenFHE 1.3.1 下兼容。

当前两个程序均已为 RISC-V 构建完成（`bin/small{,_rvv}/`），只待选定 Phase 1 执行方式。

## 实测结果（2026-06-05）

qemu 生成数据集（~60s），gem5 计时 MatVec：

| | Scalar | RVV | 加速比 |
|---|--------|-----|--------|
| MatVec-64（旧污染基线）| 523,838,378 cyc | 220,713,354 cyc | 2.37×（失真）|
| **MatVec-64（干净基线,2026-06-06）** | **620,043,488 cyc** | **220,713,354 cyc** | **2.81×** |

> ⚠️ 旧 2.37× 的 scalar 基线被向量 NTT 注入污染（NTT 实为向量）。干净基线重测后 **2.81×**。
> 详见 REPORT_2026-06-06_BASELINE_FIX.md。

## 注意

- gem5 里的 Phase 2 仍跑真实的 keyswitch（EvalRotate）、密文乘明文、密文加，
  这些正是我们已向量化的热路径，周期数完全真实，不是估算。
- 这取代了之前 REPORT 里"组件叠加法估算 2.41×"的近似，给出了 MatVec 端到端实测。
