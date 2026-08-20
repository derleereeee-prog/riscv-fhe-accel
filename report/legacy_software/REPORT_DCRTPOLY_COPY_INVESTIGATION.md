> ⚠️ **历史快照**：本报告 scalar 基线后被发现被向量 NTT 注入污染，CKKS/TFHE 加速比数字已被 REPORT_2026-06-06_BASELINE_FIX.md 修正（NTT 1×→7×, EvalRotate 1.99×→3.06×, MatVec→2.81×, TFHE→4.48×）。本文保留为历史记录。

# 调研报告：Keyswitch "接口拷贝开销"（45%）的真相与优化空间

**日期：2026-06-05**
**平台：RISC-V RVV（VLEN=512），gem5 v24.1.0.2 O3CPU，OpenFHE 1.3.1，N=4096**
**调研对象：EvalRotate 中占 45.3% 的 "Other / DCRTPoly copy" 开销**

---

## 〇、结论速览

1. **45% 这个数字是真实的**——它是 wall-clock 周期里没有落在任何叶子内核（NTT/Barrett/CRT/ModAdd）上的部分，profile 通过"函数总量 − 内部叶子内核"反推得到，不是估算噪声。

2. **但我之前把机制说错了**。我先前写的"`GetElementAtIndex`/`SetElementAtIndex` 每次按值拷贝 32KB"是**不准确的**：
   - `GetElementAtIndex` 返回 **const 引用，不拷贝**（dcrtpoly-interface.h:308）
   - `SetElementAtIndex(i, 右值)` 走 **move 重载，不深拷贝**（:328）

3. **真正的开销来自两个不同的机制：**
   - **FastKSCoreExt（~19.6%）**：算子链 `a + b*c` 里每个 `operator*`/`operator+` 内部的 `auto tmp(*this)` **复制构造**——每次内层迭代分配并 memcpy **2 个 32KB 多项式**。
   - **PrecomputeCore（~19.1%）**：装配扩展 CRT 表示时的**真深拷贝**（`SetElementAtIndex(const&)` + `Clone()`）。

4. **可以显著减小**。最有价值的是 FastKSCoreExt：用**融合乘累加**消除全部临时分配，而这个内核（`pmul/poly_mac_rvv.c`）**已经写好了**，只差集成。预计可把 EvalRotate 从 1.99× 推到 **~2.4–2.5×**。

---

## 一、被调研的数字从哪来

来自 2026-05-30 的 10 计数器 profile（`bench_ks_profile`）。方法：用 override.o 给
`EvalKeySwitchPrecomputeCore`、`EvalFastKeySwitchCoreExt`、`2×ApproxModDown` 三个函数整体计时，
再减去它们内部已计时的叶子内核（NTT/Barrett/SwitchCRT/ModAdd），差值即"接口/拷贝"开销：

| 来源 | 周期 | 占 EvalRotate |
|------|------|--------------|
| FastKSCoreExt 非叶子部分 | ~1,376,000 | **19.6%** |
| PrecomputeCore 非叶子部分 | ~1,347,000 | **19.1%** |
| 框架杂项（DCRTPoly 构造/析构）| ~466,000 | 6.6% |
| **合计 Other** | **~3,189,000** | **45.3%** |

所以 45% 不是单一来源，是三块。下面逐一拆。

---

## 二、机制一：FastKSCoreExt 的临时分配（19.6%）

### 2.1 热循环

`keyswitch-hybrid.cpp:466`（内积主体，对 numDigits × sizeQlP × 2 个塔循环）：

```cpp
cTilda0.SetElementAtIndex(i, cTilda0.GetElementAtIndex(i) + cji * bji);
```

### 2.2 实际发生了什么

逐项展开（`cji`/`bji` 是单塔 `PolyImpl`，N=4096 个 64-bit 系数 = 32KB）：

| 子表达式 | 调用 | 代价 |
|---------|------|------|
| `cji * bji` | `PolyImpl::Times` | **`auto tmp(*this)` 复制构造**：malloc 32KB + memcpy 32KB；然后 `ModMulNoCheckEq`（Barrett VV，已计时）|
| `GetElementAtIndex(i)` | 返回 const 引用 | 0 |
| `(const&) + (临时)` | `PolyImpl::Plus` | **又一次 `auto tmp(*this)`**：malloc 32KB + memcpy 32KB；然后 `ModAddEq`（已计时）|
| `SetElementAtIndex(i, 右值)` | move 重载 | move（廉价）+ 释放旧值 |

`PolyImpl::Times` 源码确认（poly.h:254）：
```cpp
PolyImpl Times(const PolyImpl& rhs) const override {
    ...
    auto tmp(*this);                       // ← 复制构造：32KB malloc + memcpy
    tmp.m_values->ModMulNoCheckEq(*rhs.m_values);  // ← Barrett（计入 9.5%）
    return tmp;
}
```

**所以"copy"确实存在，但不在 Get/Set，而在算子内部的 `auto tmp(*this)`。**

### 2.3 量级估算（为什么这么大）

每次内层迭代：2 次 malloc(32KB) + 2 次 memcpy(32KB) + 2 次 free。
- memcpy 32KB ≈ 32768/64 = 512 次 cacheline 写，O3 核上约 ~500–1000 cyc/次
- malloc/free 32KB（glibc，非池化）≈ 数百 cyc/次
- 单次迭代纯开销 ≈ 2×(800+400) ≈ **~2400 cyc**，而其中真正的 Barrett+ModAdd 计算也才几千 cyc

迭代次数：numDigits(3) × sizeQlP(7) × 2(cTilda0/1) × （baby+giant 旋转复用）≈ 每次 keyswitch 几十次，
EvalRotate 全程累计到 ~1.38M cyc，与实测 19.6% 吻合。

---

## 三、机制二：PrecomputeCore 的真深拷贝（19.1%）

### 3.1 拷贝点

`keyswitch-hybrid.cpp` 三处都是 `SetElementAtIndex(i, GetElementAtIndex(...))`——
GetElementAtIndex 返回 **const 引用（左值）**，绑定到 SetElementAtIndex 的 **const& 重载 → 深拷贝**：

```cpp
:376   partsCt[part].SetElementAtIndex(i, c.GetElementAtIndex(idx));         // 拷贝输入密文的塔
:384   auto partCtClone = partsCt[part].Clone();                            // 整 DCRTPoly 克隆
:402   partsCtExt[part].SetElementAtIndex(i, partsCtCompl[part].GetElementAtIndex(i));
:405   partsCtExt[part].SetElementAtIndex(i, partsCt[part].GetElementAtIndex(idx));
:408   partsCtExt[part].SetElementAtIndex(i, partsCtCompl[part].GetElementAtIndex(i - sizePartQl));
```

这是 gadget 分解时**把各塔搬进扩展 CRT 基（QlP）布局**的装配过程，是结构性的数据搬运。

### 3.2 与机制一的区别

- 机制一（FastKSCoreExt）：临时对象 malloc/free，**可以靠算法重写完全消除**。
- 机制二（PrecomputeCore）：深拷贝是为了构造一个新的内存布局（partsCtExt），**部分可省**（见下），但比机制一难。

---

## 四、能不能减小？三条路

### 路线 A（最有价值，已半成品）：FastKSCoreExt 融合乘累加

把 `cTilda0_i + cji*bji`（2 次分配）换成 **单遍向量化 MAC**：
```
acc[k] = (acc[k] + cji[k]*bji[k]) mod q     // 零临时，乘加一遍走完
```

**这个内核已经存在**：`pmul/poly_mac_rvv.c` 的 `poly_mac_rvv()`，已实现 Barrett 乘 + 条件加，
单遍 `vle→barrett→vadd→条件减→vse`，零分配。只是从未集成进 keyswitch。

集成方式（与 SignedDigitDecompose 同款）：
- 用 override.o + `--allow-multiple-definition` 覆盖 `EvalFastKeySwitchCoreExt`
- 在覆盖实现里，对每个塔取底层 `uint64_t*`（`reinterpret_cast`，参照 signed_decomp override），
  直接调 `poly_mac_rvv(acc_ptr, cji_ptr, bji_ptr, N, q, mu, ...)`
- 完全绕过 `operator*`/`operator+` 的临时对象

**预期收益**：消除 19.6% 里的绝大部分（临时分配+memcpy），同时把两次内核（Barrett 9.5% 的一部分 + ModAdd）
融合成一次访存。EvalRotate 6.8M → 估计 **~5.5M cyc**，加速比 **1.99× → ~2.46×**。

### 路线 B（较难）：PrecomputeCore 减少深拷贝

- 376 行：把 `c` 的塔搬进 partsCt，若后续不再用 `c` 的该塔，可考虑 move；但 `c` 是 const 输入，不能 move。
  可改为让 partsCt 直接**引用/视图**到 c 的塔（避免拷贝），但需要改 DCRTPoly 数据结构，侵入性大。
- 384 行 `Clone()`：克隆是为了在副本上做 INTT（SetFormat 改格式）。若能在原地或用预分配 scratch
  做 out-of-place INTT，可省一次整体克隆。
- 402/405/408 行：装配 partsCtExt。这部分搬运较难避免（构造新基），但可用 move 重载把
  `partsCtCompl` 的塔**移**进去（partsCtCompl 之后不再用）→ 把深拷贝降为 move。

**预期收益**：中等，估计能砍掉 19.1% 中的 1/3–1/2（主要靠 402/408 的 move + 省一次 Clone）。

### 路线 C（治本但侵入大）：批量塔操作

根因是 OpenFHE **逐塔（per-tower）**做算子，每塔一次函数调用 + 一次分配。
若把 sizeQlP 个塔打平成一个 (sizeQlP × N) 的大数组，一次性向量化 + 一次分配，
能同时消除机制一和机制二的大部分开销。但这要重写 DCRTPoly 的算子层，工程量大、风险高，
且违反"不大改 OpenFHE 核心"的约束，仅作为长期方向记录。

---

## 五、优先级与建议

| 路线 | 预期收益 | 工程量 | 风险 | 建议 |
|------|---------|--------|------|------|
| A：poly_mac 集成到 FastKSCoreExt | EvalRotate +0.4×～0.5× | **低**（内核已写好，仿 signed_decomp 注入）| 低 | **优先做** |
| B：PrecomputeCore move 化 | EvalRotate +0.1×～0.2× | 中 | 中 | 次选 |
| C：批量塔重写 | 理论可到 2.5–3× | 高 | 高 | 长期/论文展望 |

**结论回答老师的问题：**
1. **45% 是真的**，但它不是"接口拷贝"，而是 **算子临时对象分配（19.6%）+ 装配深拷贝（19.1%）+ 框架构造析构（6.6%）**。
2. **确实有办法减小**：路线 A 的融合 MAC 内核已经现成，集成后预计 EvalRotate 能从 1.99× 提到 ~2.46×；
   这是当前"copy 开销"里最容易、收益最大的一刀。

---

## 附：关键源码位置

| 内容 | 文件:行 |
|------|--------|
| FastKSCoreExt 热循环 | keyswitch-hybrid.cpp:466-467, 474-475 |
| PrecomputeCore 拷贝 | keyswitch-hybrid.cpp:376, 384, 402, 405, 408 |
| `PolyImpl::Times`（auto tmp 复制构造）| poly.h:254-264 |
| `GetElementAtIndex`（返回 const 引用）| dcrtpoly-interface.h:308 |
| `SetElementAtIndex`（const& 拷贝 / && move）| dcrtpoly-interface.h:318, 328 |
| 现成的融合 MAC 内核 | pmul/poly_mac_rvv.c |
