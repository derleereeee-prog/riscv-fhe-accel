# Keyswitch 热路径分析与下一步优化计划

**日期：2026-05-29**
**目标：拆解 EvalRotate "Other" 66% 的剩余开销，定位下一个 RVV 化目标**

---

## 一、背景

当前 benchmark 数字（gem5 O3CPU，N=4096，VLEN=512）：

| 版本 | EvalRotate 周期 | vs Scalar |
|------|----------------|-----------|
| Scalar | 13,536,309 | 1.00× |
| RVV（全部已注入模块） | 7,322,837 | 1.85× |

已注入的 5 个模块：NTT、Barrett（向量×向量）、ApproxSwitchCRTBasis、Automorphism、ModAdd/ModSub。

bench_ks_profile 测出的分解（该数字基于较早版本，需重跑确认）：

| 模块 | 周期（估算） | 占比 |
|------|------------|------|
| **Other** | **~4,871,000** | **~66.5%** |
| NTT | ~1,261,000 | ~17.2% |
| Barrett | ~665,000 | ~9.1% |
| Automorphism | ~525,000 | ~7.2% |

**问题：Other 里具体是什么？是否还有可以 RVV 化的算子？**

---

## 二、代码阅读过程

### 2.1 入口：KeySwitchInPlace

文件：`openfhe-development/src/pke/lib/keyswitch/keyswitch-hybrid.cpp`

```
KeySwitchInPlace(ct, ek)
  └── KeySwitchCore(cv[1], ek)
        ├── EvalKeySwitchPrecomputeCore(cv[1])  → partsCtExt（digit 分解 + UP 扩展）
        └── EvalFastKeySwitchCore(digits, ek)   → ba（密钥内积 + DOWN 压缩）
  cv[0] += ba[0]   // ModAdd，已 RVV 化
  cv[1]  = ba[1]
```

### 2.2 EvalKeySwitchPrecomputeCore（数字分解 + 基扩展 UP）

功能：将密文多项式分成 `numPartQl` 个 digit，每个 digit 从 Q_part 扩展到 QP。

```
for part = 0..numPartQl-1:
  partsCt[part]   ← 从 ct 中提取对应 limbs（纯索引赋值，无算术）
  Clone.SetFormat(COEFFICIENT)              ← INTT           [NTT ✓]
  Clone.ApproxSwitchCRTBasis(partQ → complPartQ)             [✓ override.o]
  partsCtCompl.SetFormat(EVALUATION)        ← NTT            [NTT ✓]
  partsCtExt ← 拼接 partsCt + partsCtCompl  （纯索引赋值，无算术）
```

### 2.3 EvalFastKeySwitchCoreExt（密钥内积）

功能：在扩展基 QlP 上做 `cTilda += digit[j] × key[j]`。

```cpp
for j in digits:
    for i in 0..sizeQlP:
        cTilda0[i] = cTilda0[i] + cj[i] * bj[i]
        cTilda1[i] = cTilda1[i] + cj[i] * aj[i]
```

- `cj[i] * bj[i]`：NativePoly × NativePoly → `ModMulNoCheckEq(NativeVectorT&)` → Barrett VV  **[✓ 已 RVV 化]**
- `cTilda[i] + result`：NativePoly + NativePoly → `operator+=` → `modadd_rvv_u64`  **[✓ 已 RVV 化]**

⚠ **隐患**：每次迭代通过 `GetElementAtIndex(i)` + `SetElementAtIndex(i, result)` 操作，存在 NativePoly（4096×8B = 32KB）临时对象的构造与拷贝开销。这是 DCRTPoly 接口设计问题，不易改动。

### 2.4 ApproxModDown（基压缩 DOWN，QP → Q）

文件：`dcrtpoly-impl.h` 第 988 行。每次 EvalFastKeySwitchCore 对 ct0、ct1 各调用一次，即**每次 keyswitch 共调用 2 次**。

```cpp
// Step 1: 提取 P-part，INTT
for j in 0..sizeP:
    partP[j] = m_vectors[sizeQ + j]
    partP[j].SetFormat(COEFFICIENT)    ← INTT  [NTT ✓]
    // if t > 0: partP[j] *= tInvModp[j]   （CKKS 不执行此分支）

// Step 2: 基切换 P → Q
partPSwitchedToQ = partP.ApproxSwitchCRTBasis(P, Q, ...)   [✓ override.o]

// Step 3: 合并回 Q
for i in 0..sizeQ:
    partPSwitchedToQ[i].SetFormat(EVALUATION)  ← NTT  [NTT ✓]
    ans[i] = (m_vectors[i] - partPSwitchedToQ[i]) * PInvModq[i]
    //        ┗━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━┛    ┗━━━━━━━━━━━━━┛
    //          ModSub [✓ modsub_rvv_u64]            向量×标量 Barrett [✗ 未向量化]
```

**核心发现**：Step 3 最后的 `* PInvModq[i]` 是向量 × 同一标量的 Barrett 乘法，映射到：

```cpp
// mubintvecnat.cpp（编译进 .a，非 inline，标量循环）
NativeVectorT& ModMulEq(const IntegerType& b) {
    auto bconst = bv.PrepModMulConst(mv);
    for (size_t i = 0; i < m_data.size(); ++i)
        m_data[i].ModMulFastConstEq(bv, mv, bconst);   // ← 完全标量
    return *this;
}
```

每次 keyswitch：2次 ApproxModDown × sizeQ（≈7）limbs × N=4096 元素 = **约 57K 次标量乘法**，完全未向量化。

---

## 三、参考调研：OpenPegasus

仓库：`/home/derleere/pegasus/`（阿里巴巴 Pegasus TFHE/CKKS）

调研结论：
- Pegasus 的 keyswitch（`ExternalProduct` / `LWEKeySwitch`）**全部标量实现**，无 RVV/SIMD
- ModDown 阶段使用 `multiply_poly_scalar_coeffmod()`（SEAL 标量实现）
- 密钥内积（`FMAU128`）是 element-by-element 的 `multiply_uint64` 标量循环
- **没有可直接借用的向量化参考实现**

---

## 四、剩余未向量化算子汇总

| 算子 | 调用位置 | 类型 | 估计规模（每次 EvalRotate） |
|------|---------|------|--------------------------|
| **`ModMulEq(NativeInteger)`** | ApproxModDown Step 3 | 向量×标量 Barrett | 2 × sizeQ × N = ~57K 乘法 |
| NativePoly 拷贝 | EvalFastKeySwitchCoreExt | 内存带宽 | numDigits × sizeQlP 次 32KB 拷贝 |
| DCRTPoly malloc | 各处临时对象 | 内存分配 | 多次 |

---

## 五、下一步优化计划

### 5.1 目标：向量×标量 Barrett（`ModMulEq(IntegerType)`）

与 vector×vector Barrett 的区别：标量 `b` 和预计算常量（`mu`、移位参数）在外层一次性算好，内层用 `vmul.vx`（标量广播）替代 `vmul.vv`，每次循环节省一次 gather。

```c
// 新增：pmul/barrett_scalar_rvv.c
// 功能：a[i] = a[i] * b mod q，b 是常量标量
void barrett_mul_scalar_rvv_u64(uint64_t *a, uint64_t b, size_t n,
                                 uint64_t q, uint64_t mu,
                                 int shift_hi, int shift_lo);
```

内循环伪代码（LMUL=m4，每次 32 元素）：
```
v_a  = vle64(a+j, vl)
v_hi = vmulhu.vx(v_a, mu)       // 高位乘广播 mu
v_hi = vsrl.vx(v_hi, shift)
v_qb = vmul.vx(v_hi, b)         // q * b，b 广播
v_r  = vsub.vv(v_a, v_qb)
v_r  = vminu.vx(v_r, q)         // 归约
vse64(a+j, v_r, vl)
```

**注入策略**：`ModMulEq(const IntegerType&)` 目前在 `.cpp`（`.a`），需先将其 inline 化（同 `ModMulNoCheckEq` 的改法），然后在 `mubintvecnat.h` 中加 `if constexpr` 分支注入。

### 5.2 步骤

1. 实现 `pmul/barrett_scalar_rvv.c`，函数 `barrett_mul_scalar_rvv_u64`
2. 在 `pmul/barrett_rvv.h` 添加 extern "C" 声明
3. 将 `mubintvecnat.h` 的 `ModMulEq(IntegerType)` 改为 inline，注入 RVV 路径
4. 更新 `pmul/Makefile` 和 `benchmark/Makefile`
5. 重编 benchmark，重跑 `bench_rotate` 和 `bench_ks_profile`

### 5.3 预期收益

- ApproxModDown Step 3 标量 Barrett：N=4096，每次 LMUL=m4 处理 32 元素，理论加速约 4-8×
- 对整体 EvalRotate 贡献估算：ApproxModDown 在"Other"里占一定比例，预期 EvalRotate 总加速比从 **1.85× 提升至 1.95~2.0×**

---

## 六、实施记录（2026-05-29 完成）

### 6.1 Scalar Barrett 实现与注入

| 文件 | 改动 |
|------|------|
| `pmul/barrett_scalar_rvv.c`（新建） | `barrett_mul_scalar_rvv_u64m1`，vmulhu.vx 广播 b |
| `pmul/barrett_rvv.h` | 添加 scalar 变体 extern "C" 声明 |
| `openfhe-install/.../barrett_rvv.h` | 同步添加声明 |
| `openfhe-install/.../mubintvecnat.h` | `ModMulEq(IntegerType)` 改 inline + RVV 注入 |
| `pmul/Makefile` | 添加 `barrett_scalar_rvv.o` / `barrett_scalar_rvv_prof.o` 目标 |
| `benchmark/Makefile` | 链接两个 scalar 变体（normal + prof） |

**实测结果**：EvalRotate 7,322,837 → 6,805,362（1.85× → 1.99×），节省 517K cycles。

### 6.2 Profile 计数器扩展（4 → 7 个）

| 新插桩文件 | 计数器 | 覆盖模块 |
|-----------|--------|---------|
| `decomp/switch_crt_basis_rvv.c` | `g_prof_switch_crt` | ApproxSwitchCRTBasis UP+DOWN |
| `pmul/barrett_scalar_rvv.c` | `g_prof_barrett_scalar` | ApproxModDown scalar 乘 |
| `pmul/modadd_rvv.c` | `g_prof_modadd` | ModAdd + ModSub |

`automorph/profile_counters.h` 新增 3 个 extern 声明。
`bench_ks_profile.cpp` 输出 7 行 + Accounted 小计 + Other（真正框架开销）。

## 七、详细 Profile 结果（2026-05-29）

*待 gem5 运行完成后填写。*
