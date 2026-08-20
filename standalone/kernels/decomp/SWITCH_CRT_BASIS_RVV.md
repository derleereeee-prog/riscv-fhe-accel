# ApproxSwitchCRTBasis RVV 实现说明

## 背景

`ApproxSwitchCRTBasis`（ModUp）是 CKKS Hybrid Keyswitch 的核心步骤，
将 sizeQ 个 RNS limb 转换到 sizeP 个输出 limb。
Profiling 显示其占 EvalRotate 总耗时的 **79%**（scalar 基线下）。

标量热点代码（`dcrtpoly-impl.h`，HAVE_INT128 路径）：

```cpp
for (ri = 0; ri < N; ri++) {
    for (i = 0; i < sizeQ; i++)
        x[i] = src[i][ri] × QHatInvModq[i]  mod qi    // 标量 Barrett
    for (j = 0; j < sizeP; j++)
        sum[j] += Σ_i x[i] × QHatModp[i][j]           // 标量 128-bit MAC
        dst[j][ri] = BarrettUint128ModUint64(sum[j])   // 标量 128-bit reduce
}
```

---

## RVV 向量化思路

改为 **limb-major + 系数向量化**，将 ri 维度向量化（N=4096 个系数一批处理）：

**Pass 1**（对每个 input limb i）：
```
x[i][0..N] = src[i][0..N] × QHatInvModq[i]  mod qi   (vector Barrett ModMulFastConst)
```

**Pass 2**（对每个 output limb j）：
```
acc128[0..N] = Σ_i x[i][0..N] × QHatModp[i][j]       (vector 128-bit MAC)
dst[j][0..N] = barrett128_reduce(acc128)               (vector Barrett128)
```

---

## 两个实现版本

### V1：vmulhu + per-step carry（原始版）

Pass 2 内层循环（per sizeQ 步）：

```c
prod_lo = vmul_vx(vx, c)
prod_hi = vmulhu_vx(vx, c)          // 64-bit 高位
old_lo  = acc_lo
acc_lo  = vadd_vv(acc_lo, prod_lo)
carry   = vmsltu_vv(acc_lo, old_lo) // 溢出检测
carry_v = vmerge(zero, one, carry)
acc_hi  = vadd(acc_hi, prod_hi) + carry_v
```

- **每步指令数**：约 8 条（不含 load）
- **carry 跟踪**：每个 sizeQ 步都有 vmsltu + vmerge 依赖链
- **适用范围**：任意 sizeQ，任意 modulus bit-width

---

### V2：32-bit split + deferred carry（当前活跃版）

每个 64-bit 值拆成 32-bit 高低半，利用"32-bit × 32-bit → 64-bit 无溢出"的性质，
将乘法结果分解为四个独立 64-bit 子累加器，**把 carry 处理推迟到 sizeQ 循环结束后**：

```
x = x_hi*2^32 + x_lo,  c = c_hi*2^32 + c_lo
x×c = x_hi*c_hi*2^64 + (x_lo*c_hi + x_hi*c_lo)*2^32 + x_lo*c_lo
      ↑ acc_hh         ↑ acc_lh + acc_hl               ↑ acc_ll
```

Pass 2 内层循环（per sizeQ 步）：

```c
vx_lo = vand_vx(vx, 0xFFFFFFFF)  // 低 32 位
vx_hi = vsrl_vx(vx, 32)          // 高 32 位
p_ll  = vmul_vx(vx_lo, c_lo)     // 均 ≤ 2^32，积 < 2^64，无需 vmulhu
p_lh  = vmul_vx(vx_lo, c_hi)
p_hl  = vmul_vx(vx_hi, c_lo)
p_hh  = vmul_vx(vx_hi, c_hi)
// 仅对 acc_ll 做 carry 跟踪（唯一可能溢出的项）
acc_ll += p_ll  (with carry → acc_ll_ov)
acc_lh += p_lh  // 对 P≤62bit 的 prime 且 sizeQ < 2^(64-P) 不溢出
acc_hl += p_hl
acc_hh += p_hh
```

循环后一次性合并：

```c
mid      = acc_lh + acc_hl
final_lo = acc_ll + (mid << 32)   (with carry)
final_hi = acc_ll_ov + acc_hh + (mid >> 32) + carry
```

- **每步指令数**：约 12 条（不含 load）
- **carry 跟踪**：内层循环仅 acc_ll 一次 vmsltu；acc_lh/hl/hh 无 carry
- **硬件预期收益**：32-bit 乘法器吞吐高于 64-bit 的实现上（如部分 RISC-V 商用核），
  无需 vmulhu（最慢的向量指令之一）

#### V2 溢出安全范围

| 累加器 | 每步上界 | 溢出条件 |
|--------|---------|---------|
| acc_ll | (2^32)^2 = 2^64 | 始终可能，已跟踪 |
| acc_lh | 2^32 × 2^(P-32) = 2^P | sizeQ ≥ 2^(64-P) |
| acc_hl | 同上 | 同上 |
| acc_hh | 2^(P-32) × 2^(P-32) = 2^(2P-64) | sizeQ ≥ 2^(128-2P) |

对 CKKS 典型参数（P=50，sizeQ≤20）：acc_lh/hl/hh 均不溢出。
对 P=62 且 sizeQ≥4：acc_lh 可能溢出，需添加 carry 跟踪（此时退化接近 V1）。

---

## Benchmark 结果

平台：gem5 v24.1.0.2，O3CPU，VLEN=512，N=4096，MULT_DEPTH=5，sizeQ≈3

| 版本 | EvalRotate cycles | vs scalar |
|------|-------------------|-----------|
| scalar（无 RVV） | 13,536,309 | 1.00× |
| V1（vmulhu + per-step carry） | 7,322,837 | **1.85×** |
| V2（32-bit split，deferred carry） | 7,438,192 | 1.82× |

V2 在 gem5 上比 V1 慢约 1.6%，因为 gem5 不区分 32-bit 和 64-bit 乘法吞吐量，
而 V2 多了 vand / vsrl / 额外 vadd 指令。V2 的优势需在真实 RISC-V 硬件
（32-bit 乘法器更快的微架构）上验证。

**当前活跃版本：V2**（`approx_switch_crt_basis_rvv` → `approx_switch_crt_basis_rvv_v2`）

---

## 注入机制

`ApproxSwitchCRTBasis` 的模板实例化在 `.a` 内部，benchmark 编译时不会重新触发，
无法用普通 patch 头文件的方式注入。解决方案：

1. **patch** `openfhe-install/.../dcrtpoly-impl.h`，在 HAVE_INT128 路径替换为 RVV 调用
2. **显式实例化 override**（`dcrtpoly_approx_switch_rvv_override.cpp`）：
   ```cpp
   #include "openfhe.h"
   #include "lattice/hal/default/dcrtpoly-impl.h"
   namespace lbcrypto {
   template DCRTPolyImpl<BigVector>::ApproxSwitchCRTBasis(...) const;
   }
   ```
3. override.o（COMDAT WEAK）**放在 `--start-group` 之前**，LLD first-seen-wins
4. `objdump` 验证：`ApproxSwitchCRTBasis` 在 `0x12671c` 处 jalr 调用
   `approx_switch_crt_basis_rvv`（`0x2e54f2`）

---

## 文件列表

| 文件 | 说明 |
|------|------|
| `switch_crt_basis_rvv.h` | 公共接口声明 |
| `switch_crt_basis_rvv.c` | V1 + V2 实现，`approx_switch_crt_basis_rvv` 路由到 V2 |
| `dcrtpoly_approx_switch_rvv_override.cpp` | 显式实例化 override |
| `Makefile` | 编译规则 |
