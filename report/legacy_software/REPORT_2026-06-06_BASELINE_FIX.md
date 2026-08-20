# 关键更正报告:scalar 基线污染与修正后加速比

**日期：2026-06-06**
**平台：gem5 v24.1.0.2 O3CPU，RISC-V RVV（VLEN=512），OpenFHE 1.3.1**

---

## 一、问题：scalar 基线被向量 NTT 污染

### 1.1 现象

单独测 NTT 时，scalar 与 RVV 周期数几乎相同（"NTT 1×"），与文献 Rodrigues（TCHES 2025）的 7×~9× 严重不符。

### 1.2 根因（三重证据确认）

`openfhe-install-clang18`（本应是"无 RVV 补丁"的纯标量基线）被向量 NTT 注入污染：

1. **头文件**：`transformnat-impl.h` 的 `ForwardTransformToBitReverseInPlace` 被整段替换为 `ntt_korn_lambiote_vector` 调用
2. **静态库**：`libOPENFHEcore_static.a` 含 `U ntt_korn_lambiote_vector` / `U intt_pease_vector_mulh`——OpenFHE 把 NTT 模板**显式实例化**进 .a，污染被烘焙进库
3. **起源**：layer1 早期（做 automorph/NTT）整个项目只有 clang18 一个库，注入直接打在它身上；后来另建 openfhe-install 做全向量版，clang18 改当基线但**早期 NTT 注入未摘**

### 1.3 污染范围：仅 NTT

逐算子审计（clang18 基线）：

| 算子 | clang18 基线状态 | 是否污染 |
|------|------|------|
| **NTT/INTT** | 向量（注入烘焙进 .a） | **是 ✗** |
| Automorph | 头文件注入但 .a 未实例化调用（实测 jal=0） | 否 ✓ |
| Barrett VV / scalar | clang18 未注入 | 否 ✓ |
| ModAdd / ModSub | clang18 未注入 | 否 ✓ |

原因：Barrett/ModAdd 是后期才注入的，只打进 openfhe-install，从未碰 clang18。所以**只有 NTT 的 scalar 基线是假标量（实为向量）**。

### 1.4 影响

- **单独 NTT 加速比**：完全失真（假 1×，真 ~7×）
- **端到端算子**（EvalRotate/EvalMult/MatVec/TFHE）：仅基线中 NTT 那一部分被高估速度 → 整体加速比被**低估**。Barrett/ModAdd 部分的对比一直正确。

---

## 二、修复

1. 备份 clang18 被污染头文件（`.vecbak_*`）
2. 用 `openfhe-development` git HEAD 干净源码，独立 build 目录全量重编译，install 到 `openfhe-install-clang18`
3. 验证：新 `.a` 含 0 处向量 NTT 引用；所有 scalar 二进制 jal-to-vector-NTT = 0
4. 还原 openfhe-development 注入源码（保 RVV 库可重建）

注入生效性全面审计结论：scalar 基线整列向量符号 jal=0（干净）；RVV 库每个算子都真调用向量实现（无反向污染）。**全项目唯一污染点就是 NTT scalar 基线，已修复。**

---

## 三、修正后加速比（干净基线）

### 3.1 NTT kernel（决定性修正）

| N | 干净标量 | RVV | **真实加速比** | 旧（污染）|
|---|---------|-----|--------------|----------|
| 1024 | 47,001 | 6,678 | **7.04×** | 1.00×（假）|
| 4096 | 213,981 | 31,849 | **6.72×** | 1.00×（假）|

与 Rodrigues Table 2（gem5 1×512，p=1024=9.03×）同量级，证实向量 NTT 有效。

### 3.2 CKKS 端到端

| 算子 | 干净标量 | RVV | **修正加速比** | 旧 |
|------|---------|-----|--------------|-----|
| EvalRotate | 20,848,532 | 6,805,362 | **3.06×** | 1.99× |
| EvalMult(ct,pt) | 5,669,669 | 1,934,585 | **2.93×** | 2.61× |
| EvalAdd | 157,704 | 159,301 | **~1.0×** | 4.01× |
| MatVec-64 | 620,043,488 | 220,713,354 | **2.81×** | 2.37× |

EvalRotate 修正幅度最大（1.99→3.06×），因 keyswitch NTT 密集，基线污染影响最重。
MatVec 实测 2.81×（端到端有摊销，低于分量投影 3.15×，以实测为准）。

**EvalAdd 反转（4.01×→~1.0×）的原因**：干净基线用 `-march=rv64gcv` 编译，clang 对
ModAdd 这种平凡循环（`r[i]=(a[i]+b[i])%q`）**自动向量化**。我们手写的 modadd_rvv 相比
编译器自动向量化无额外收益。旧 4.01× 是对一个 ModAdd 无法自动向量化的旧版本基线测的。
NTT(7×)/Barrett(2.3×) 编译器搞不定（twiddle 索引 / 128位 Shoup），手写收益真实。

### 3.3 TFHE gate bootstrap（N=1024）——实测干净基线

bench_tfhe_core 干净基线实测：NTT(1024) fwd+inv per-pair=97,035（≈standalone 47,001×2）；
ModMul(1024) per-op=12,747。

**额外发现：旧 clang18 不仅 NTT 被污染，整个库还是 layer1 时期的旧 OpenFHE 版本**，
而 RVV 库 openfhe-install 是 git HEAD base。重建顺带修了版本不匹配：

- NTT：旧基线太快（向量）→ 加速比被**低估** → ↑
- ModMul：旧基线太慢（旧版本标量 18,369）→ 加速比被**高估** → ↓（3.34×→2.32×）

| 操作 | 次数 | 干净标量 | RVV | 加速 |
|------|------|---------|-----|------|
| NTT | 3018 | 146.4M | 20.2M | 7.25× |
| ModMul | 6036 | 77.0M | 33.2M | 2.32× |
| SignedDecompose | 1006 | 30.9M | 3.4M | 9.11× |
| **合计** | | **254.3M** | **56.8M** | **≈4.48×** |

TFHE 从 2.37× → **~4.48×**（NTT 去污染推高、ModMul 版本修正回拉，净增显著）。

---

## 四、对历史结论的影响

| 历史数字 | 状态 | 修正 |
|---------|------|------|
| NTT 1×（"架构墙"）| **错误** | 真 7.04×（N=1024）/ 6.72×（N=4096）；"NTT 无效/打平/小N架构限制"全部作废 |
| CKKS EvalRotate 1.99× | 低估 | **3.06×** |
| CKKS EvalMult 2.61× | 低估 | **2.93×** |
| CKKS MatVec 2.37× | 低估 | **2.81×** |
| TFHE 2.37× | 低估 | **~4.48×** |
| TFHE ModMul 3.34× | **高估**（旧版本基线偏慢）| 2.32× |
| EvalAdd 4.01× | **错误** | ~1.0×（编译器已自动向量化 ModAdd）|

**三重修正**，旧 clang18 基线同时有三个问题，重建一次全修：
1. **NTT 注入污染**（NTT 实为向量）→ NTT 及含 NTT 算子被**低估** → 上调
2. **OpenFHE 版本陈旧**（layer1 期）→ ModMul 等被**高估** → 下调
3. **无自动向量化**（旧版 ModAdd 编译器无法自动向量化）→ ModAdd 被**高估** → 下调

新基线 = git HEAD 源码 + `-march=rv64gcv`，口径是"**手写 RVV vs 编译器自动向量化（已开 V）**"，
比纯标量更保守、更严格、更可比。

---

## 五、防复发机制（建议）

- clang18 永久纯标量基线，openfhe-install 永久全向量，两库独立共存
- 每次测量前用注入审计脚本核对两库状态（scalar 二进制向量符号 jal 必须全 0）
