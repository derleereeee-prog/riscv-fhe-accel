下面按 **OpenFHE 当前 RNS-CKKS 实现**来讲，重点不是只复述 CKKS 论文，而是把它拆成可以映射到 FPGA、ASIC、GPU 或专用协处理器上的数据流。OpenFHE 当前官方版本为 1.5.1；其 CKKS 路径使用 `DCRTPoly`、RNS 模数链、NTT 表示和 Hybrid key switching。([GitHub][1])

---

# 1. 先建立整体数据流

```text
应用侧实数/复数向量
        │
        ▼
CKKS Encode
Special-IFFT → 乘缩放因子 Δ → 舍入为整数
→ 映射到多个 RNS 模数 qi → 每个 tower 做 NTT
        │
        ▼
Plaintext<DCRTPoly>
        │
        ▼
RLWE Encrypt
        │
        ▼
Ciphertext = (c0, c1)
每个 ci = L 个 RNS tower × N 个 NTT-domain residues
        │
        ├── Add/Sub：逐 tower、逐 NTT 点加减
        ├── Ct-Pt Mult：逐 tower、逐 NTT 点乘
        ├── Ct-Ct Mult：产生 (d0,d1,d2)
        │       └── Relinearization / Hybrid KeySwitch
        │               └── 回到两个分量
        ├── Rescale：除以最后模数并删除最后 tower
        ├── Rotate：KeySwitch + Automorphism permutation
        └── Bootstrap：
              Modulus Raise
              → CoeffToSlots
              → Approximate Modular Reduction
              → SlotsToCoeffs
        │
        ▼
Decrypt：c0 + c1·s [+ c2·s² ...]
        │
        ▼
CRT 重构 → 除以 scale → Special-FFT
        │
        ▼
近似实数/复数向量
```

对加速器来说，**编码前和解码后的复数 FFT 通常在 Host 上完成**。进入同态计算核心以后，数据基本全部是：

> 多项式 × RNS tower × NTT 点上的模整数。

---

# 2. CKKS 的数学对象

设环维度为 (N)，通常 (N) 是 2 的幂：

[
R=\mathbb Z[X]/(X^N+1)
]

对应 cyclotomic order：

[
M=2N
]

在 level (l) 上，密文模数是：

[
Q_l=\prod_{i=0}^{l}q_i
]

每个 (q_i) 通常选择为支持长度 (N) 的 negacyclic NTT 的素数。

CKKS 最大槽数为：

[
n_{\mathrm{slots}}=\frac N2
]

因为复数槽来自 (X^N+1) 的共轭嵌入对。OpenFHE 参数生成也限制 batch size 不超过 (N/2)，未指定时默认采用满槽打包。

---

## 2.1 近似编码

给定复数向量：

[
\mathbf z=(z_0,\ldots,z_{S-1})\in\mathbb C^S
]

CKKS 先利用 canonical embedding 的逆变换得到环上的复系数，然后乘以缩放因子 (\Delta)，最后舍入为整数：

[
m(X)\approx
\left\lfloor
\Delta\cdot \sigma^{-1}(\mathbf z)
\right\rceil
]

这里的“近似”来自两部分：

1. 浮点到整数的舍入误差；
2. 密文运算和 rescale 引入的误差。

解码时：

[
\mathbf z'
\approx
\sigma(m)/\Delta
]

原始 CKKS 的核心思想就是通过 scale 把近似实数计算嵌入整数多项式环。([IACR Eprint Archive][2])

---

# 3. OpenFHE 中的物理数据结构

这是加速器设计最关键的部分。

## 3.1 `DCRTPoly`

逻辑上的一个多项式：

[
a(X)\in R_{Q_l}
]

在 OpenFHE 里保存成多个 RNS tower：

[
a
\longleftrightarrow
(a\bmod q_0,\ldots,a\bmod q_l)
]

每个 tower 都是一个 `NativePoly`：

```text
DCRTPoly
├── tower 0: NativePoly mod q0, N entries
├── tower 1: NativePoly mod q1, N entries
├── ...
└── tower L-1: NativePoly mod qL-1, N entries
```

OpenFHE 的 `DCRTPolyImpl` 本质上维护一个 `NativePoly` 向量；在 `Format::EVALUATION` 下，多项式乘法要求两个操作数都处于 NTT 域，然后逐 tower、逐点相乘。

因此硬件中可把一个密文看成三维张量：

[
C[\text{component}][\text{tower}][\text{NTT index}]
]

常规密文：

[
C[2][L][N]
]

乘法之后、relinearization 之前：

[
C[3][L][N]
]

---

## 3.2 密文元数据

除了多项式数据，还必须维护：

| 元数据             | 含义                          |
| --------------- | --------------------------- |
| `level`         | 已经从模数链中删除了多少 level          |
| `noiseScaleDeg` | scale 的次数/degree，不是噪声 bit 数 |
| `scalingFactor` | 当前实际近似缩放因子                  |
| `slots`         | 当前有效槽数                      |
| `keyTag`        | 应使用哪组 evaluation keys       |
| tower 数量        | 当前 (Q_l) 包含多少个素数            |

其中最容易出错的是：

> `noiseScaleDeg` 不是实际噪声大小，而是当前密文携带了多少次基础 scaling factor。

通常：

* 新编码/新加密密文：`noiseScaleDeg = 1`
* 两个 degree-1 密文相乘：输出 degree 2
* rescale 后：回到 degree 1

OpenFHE 的乘法和 rescale 会显式更新这些字段。

---

# 4. 参数生成与模数体系

典型参数包括：

```cpp
CCParams<CryptoContextCKKSRNS> parameters;
parameters.SetMultiplicativeDepth(depth);
parameters.SetScalingModSize(scaleBits);
parameters.SetFirstModSize(firstModBits);
parameters.SetBatchSize(slots);
parameters.SetKeySwitchTechnique(HYBRID);
parameters.SetScalingTechnique(...);
```

参数生成最终构造：

[
Q=q_0q_1\cdots q_{L-1}
]

Hybrid key switching 还会构造辅助基：

[
P=p_0p_1\cdots p_{K-1}
]

所以 key switching 临时工作在：

[
QP
]

而普通密文工作在：

[
Q_l
]

OpenFHE 会根据：

* `firstModSize`
* `scalingModSize`
* 模数个数
* Hybrid auxiliary modulus (P)
* 安全级别
* secret distribution

估计总 (\log(QP))，再选择或验证 ring dimension (N)。参数生成结束后还会预计算全部 CRT、basis conversion、rescale 和 key-switch 常量。

---

## 4.1 Composite scaling

当前 OpenFHE 还支持：

* `COMPOSITESCALINGAUTO`
* `COMPOSITESCALINGMANUAL`

此时一个逻辑 scaling modulus 可能由多个较小的物理 prime 组成：

[
q^{(\mathrm{logical})}_j
========================

\prod_{r=0}^{d_c-1}q_{j,r}
]

其中：

[
d_c=\texttt{compositeDegree}
]

这意味着：

> 一个逻辑 rescale level 可能需要删除 `compositeDegree` 个物理 RNS tower。

加速器控制器不能把“一个 level”等同于“一个 prime”。

---

# 5. OpenFHE 的 CKKS 编码数据流

OpenFHE 的实现位于：

```text
src/pke/lib/encoding/ckkspackedencoding.cpp
```

具体流程如下。

## 5.1 输入槽扩展

```text
输入 value[0:S]
        │
        ├── 补零到 slots
        ▼
inverse[0:slots]
```

## 5.2 Special inverse FFT

OpenFHE 调用：

```cpp
DiscreteFourierTransform::FFTSpecialInv(inverse, ringDim * 2);
```

得到 canonical embedding 逆变换后的值。

## 5.3 乘缩放因子并舍入

64-bit `NativeInteger` 路径中，大致执行：

[
u_i=\operatorname{round}(\Delta\cdot\Re(\text{inverse}_i))
]

[
v_i=\operatorname{round}(\Delta\cdot\Im(\text{inverse}_i))
]

实部和虚部暂时存放在长度 (2S) 的整数向量中：

```text
temp[0:S-1]       = real parts
temp[S:2S-1]      = imaginary parts
```

当输入乘 scale 后超过 native word 可表示范围时，OpenFHE 会分离一个 `approxFactor`，先缩小后再通过 CRT 乘法恢复，避免直接转换溢出。

## 5.4 映射到多项式系数

对于稀疏槽打包：

[
\text{gap}=\frac{N}{2S}
]

数据被写入间隔位置：

```text
coefficient[gap * i]
```

其余系数为 0。

## 5.5 分发到每个 RNS tower

对每个 (q_j)：

[
m_j[k]=m[k]\bmod q_j
]

形成 coefficient-domain 的 `NativePoly`。

## 5.6 转换到 NTT 域

最后：

```cpp
GetElement<DCRTPoly>().SetFormat(Format::EVALUATION);
```

因此输出 plaintext 通常已经是：

```text
Plaintext
└── DCRTPoly
    └── L × N NTT residues
```

OpenFHE 的 CKKS encoder 目前只支持 `DCRTPoly`，编码完成后直接切换到 evaluation/NTT format。

---

# 6. KeyGen、Encrypt 和 Decrypt

## 6.1 私钥

私钥为小系数多项式：

[
s\leftarrow \chi_s
]

根据配置可能是：

* Gaussian
* uniform ternary
* sparse ternary

并直接转换到 NTT 域。

---

## 6.2 公钥

采样：

[
a\leftarrow R_Q
]

[
e\leftarrow\chi_e
]

构造：

[
b=n_s e-a s
]

其中 (n_s) 是 OpenFHE 的 `noiseScale`。CKKS 常见情况下可以把它理解为 1。

公钥：

[
pk=(b,a)
]

OpenFHE 源码直接实现了：

```cpp
b = ns * e - a * s;
```

---

## 6.3 公钥加密

采样短多项式 (v) 和误差 (e_0,e_1)：

[
c_0=bv+n_s e_0+m
]

[
c_1=av+n_s e_1
]

解密时：

[
\begin{aligned}
c_0+c_1s
&=bv+av s+m+n_s(e_0+e_1s)\
&=m+n_s(ev+e_0+e_1s)
\end{aligned}
]

OpenFHE 先生成 encryption of zero，再把 plaintext 加到第一个密文分量。

---

## 6.4 私钥加密

私钥加密路径为：

[
c_0=n_s e-a s+m
]

[
c_1=a
]

这条路径比公钥加密少一次公钥乘法，但评估阶段的数据格式相同。

---

## 6.5 解密

对于具有 (k+1) 个分量的密文：

[
m'=
c_0+c_1s+c_2s^2+\cdots+c_ks^k
\pmod {Q_l}
]

常规 relinearized 密文只有两个分量：

[
m'=c_0+c_1s
]

OpenFHE `DecryptCore` 会逐次计算 (s,s^2,\ldots)，累加所有分量。之后转换回 coefficient domain；如果剩余多个 tower，会执行 CRT interpolation。

---

# 7. 基础同态算子的完整数据流

# 7.1 Ciphertext 加法

假设：

[
ct_a=(a_0,a_1),\qquad
ct_b=(b_0,b_1)
]

结果：

[
ct_c=(a_0+b_0,\ a_1+b_1)
]

硬件数据流：

```text
检查 level / tower 数 / scale degree
        │
        ├── 必要时 LevelReduce / Rescale / scale correction
        ▼
for component
  for tower
    for index
      out = add_mod(in0, in1, qi)
```

纯核心加法的复杂度：

[
O(2LN)
]

不需要 NTT，不需要 key switching。

但是 OpenFHE 的自动 scaling 模式下，真正执行逐点加法之前可能调用 `AdjustForAddOrSubInPlace`，使两个密文的：

* tower 数
* level
* `noiseScaleDeg`
* `scalingFactor`

一致。之后才执行逐分量加法。

---

# 7.2 Ciphertext-Plaintext 乘法

设 plaintext 为 (p)：

[
ct'=(c_0p,c_1p)
]

在 NTT 域中就是逐点乘法：

```text
for component = 0..1
  for tower = 0..L-1
    for k = 0..N-1
      out[component][tower][k]
          = c[component][tower][k]
            * p[tower][k] mod qi
```

计算量：

[
2LN
]

次模乘。

它不产生 (s^2) 项，所以：

* 不需要 relinearization；
* 不需要读取 evaluation key；
* 通常明显便宜于 ciphertext-ciphertext 乘法。

不过 scale 会相乘：

[
\Delta_{\mathrm{out}}
=====================

\Delta_{\mathrm{ct}}\Delta_{\mathrm{pt}}
]

OpenFHE 会先把 plaintext morph 成与 ciphertext 相同的 level/tower 结构，完成 scale 和 level 对齐，再逐点乘。

---

# 7.3 Ciphertext-Ciphertext 乘法

设：

[
ct_a=(a_0,a_1)
]

[
ct_b=(b_0,b_1)
]

原始乘积为：

[
d_0=a_0b_0
]

[
d_1=a_0b_1+a_1b_0
]

[
d_2=a_1b_1
]

满足：

[
d_0+d_1s+d_2s^2
===============

(a_0+a_1s)(b_0+b_1s)
]

OpenFHE 的普通 2×2 raw multiply 直接执行上述 4 次多项式乘法。因为多项式处于 NTT 域，每次多项式乘法实际是 (LN) 次 pointwise modular multiplication。

数据流：

```text
a0 ─────× b0 ───────────────→ d0
 │
 ├──────× b1 ─┐
 │             ├── add ─────→ d1
a1 ─────× b0 ─┘
 │
 └──────× b1 ───────────────→ d2
```

OpenFHE raw kernel 的计算量约为：

[
4LN
]

次模乘，加上 (LN) 次模加。

平方有专门路径：

[
d_0=c_0^2
]

[
d_1=2c_0c_1
]

[
d_2=c_1^2
]

只需要 3 次多项式 pointwise multiplication。

乘法后：

[
\Delta_{\mathrm{out}}=\Delta_a\Delta_b
]

如果两个输入都是基础 scale：

[
\Delta_a\approx\Delta_b\approx\Delta
]

那么输出 scale 约为：

[
\Delta^2
]

同时密文暂时从两个分量增长为三个分量。

---

# 8. Relinearization / Hybrid Key Switching

这是 CKKS 加速器最重要的 kernel 之一。

乘法后的密文：

[
(d_0,d_1,d_2)
]

是在 secret basis：

[
(1,s,s^2)
]

下表示的。为了恢复为两个分量，需要把：

[
d_2s^2
]

转换成：

[
u_0+u_1s
]

然后：

[
c'_0=d_0+u_0
]

[
c'_1=d_1+u_1
]

---

## 8.1 Evaluation key 生成

乘法 evaluation key 本质上是一个从旧 secret (s^2) 到新 secret (s) 的 key-switch key。

OpenFHE 中：

```cpp
privateKeySquared = s * s;
KeySwitchGen(privateKeySquared, privateKey);
```

即生成 (s^2\rightarrow s) 的转换材料。

Hybrid key switching 的 evaluation key 工作在扩展基 (QP) 中。对每个 Q partition，evaluation key 近似满足：

[
b_j+a_js
========

P\cdot s_{\mathrm{old},j}+e_j
]

这里旧 secret 对 relinearization 来说是 (s^2)。

OpenFHE 在 evaluation key 生成时构造 QP basis，并按 Q partition 生成 `AVector` 和 `BVector`。

---

## 8.2 Hybrid KeySwitch 四个阶段

设当前 level 有 (L) 个 Q tower。将 Q 划分为 (d) 个 digit，每个 digit 最多包含 (\alpha) 个 tower：

[
d=\left\lceil\frac L\alpha\right\rceil
]

### 阶段 A：Digit decomposition

不是传统按 (2^w) 分解，而是按 RNS tower partition：

```text
Q = Qpart0 × Qpart1 × ... × Qpart(d-1)
```

对输入多项式 (d_2)，每个 digit 提取对应的 Q towers。

---

### 阶段 B：Basis extension / ModUp

每个 digit 最初只在自己的 Q partition 中有值，需要扩展到：

[
Q_lP
]

OpenFHE 的主要路径：

```text
提取当前 Q partition
      │
      ▼
INTT / coefficient format
      │
      ▼
ApproxSwitchCRTBasis
当前 partition → 其余 Q towers + P towers
      │
      ▼
NTT / evaluation format
      │
      ▼
完整 QlP digit
```

OpenFHE `EvalKeySwitchPrecomputeCore` 会完成 partition 提取、basis conversion 和 QP digit 组装。

---

### 阶段 C：Evaluation-key MAC

对所有 digit：

[
u_0^{QP}
========

\sum_{j=0}^{d-1}
\mathrm{digit}_j\cdot B_j
]

[
u_1^{QP}
========

\sum_{j=0}^{d-1}
\mathrm{digit}_j\cdot A_j
]

这是典型的大规模流式 MAC：

```text
for digit j
  for tower i in QlP
    for NTT index k
      out0[i][k] += digit[j][i][k] * B[j][i][k]
      out1[i][k] += digit[j][i][k] * A[j][i][k]
```

OpenFHE 的 fast key-switch core 正是逐 digit、逐 QP tower 做这两个乘加。

计算量约为：

[
2d(L+K)N
]

次模乘加，其中 (K) 是 P tower 数。

---

### 阶段 D：ApproxModDown

MAC 的输出还在 (QP) basis，需要降回 (Q_l)：

[
QP\rightarrow Q_l
]

OpenFHE 对两个输出分量分别调用：

```cpp
ApproxModDown(...)
```

然后与 (d_0,d_1) 相加，并删除 (d_2)。

最终：

```text
(d0, d1, d2)
      │
      ├── KeySwitchCore(d2)
      │       └── (u0, u1)
      ▼
(d0 + u0, d1 + u1)
```

---

## 8.3 为什么 key switching 是主要瓶颈

与原始乘法相比，key switching 额外包含：

* 多个 INTT；
* 多个 NTT；
* Q partition 到 QP 的 basis extension；
* 大量 evaluation-key 读取；
* (2d(L+K)N) 级别的 MAC；
* QP 到 Q 的 mod-down。

它经常不是纯计算受限，而是：

> evaluation-key memory bandwidth + basis-conversion bandwidth 受限。

---

# 9. Rescale / ModReduce

CKKS 乘法之后 scale 从 (\Delta) 变成约 (\Delta^2)。选择最后一个模数 (q_l\approx\Delta)，执行：

[
ct'
\approx
\operatorname{round}\left(\frac{ct}{q_l}\right)
\pmod{Q_{l-1}}
]

则：

[
\Delta'
=======

\frac{\Delta^2}{q_l}
\approx\Delta
]

同时删除最后一个 RNS tower。

---

## 9.1 OpenFHE 的 rescale 数据流

OpenFHE 的 CKKS rescale 调用：

```cpp
DropLastElementAndScale(...)
```

对每个密文分量都执行。

底层 kernel 为：

```text
输入 towers:
q0, q1, ..., q(l-1), ql
                       │
                       ├── 取出最后 tower cl
                       └── INTT，得到 coefficient-domain cl

删除 ql tower

对每个剩余 qi:
    cl coefficient
        │
        ├── SwitchModulus ql → qi
        ├── 乘预计算 correction constant
        └── 必要时 NTT
                         │
原 ci ──乘 ql^-1 mod qi──┼── add ──→ 新 ci
```

源码执行顺序是：

1. 拷贝最后 tower；
2. 将最后 tower 转到 coefficient format；
3. 删除最后 tower；
4. 对每个剩余 (q_i)，执行 modulus switching；
5. 乘预计算修正常量；
6. 与原 tower 乘 (q_l^{-1}\bmod q_i) 后的结果相加。

因此 rescale 并不是“简单丢掉最后一个 tower”。

---

## 9.2 `LevelReduce` 和 `ModReduce` 不一样

### `LevelReduce`

```text
只删除 tower
不做除法
不改变数值 scale
```

用于 level 对齐。

### `ModReduce` / Rescale

```text
近似除以最后模数
删除 tower
更新 scalingFactor
降低 noiseScaleDeg
```

OpenFHE 的 `LevelReduceInternalInPlace` 只调用 `DropLastElements`；`ModReduceInternalInPlace` 则调用 `DropLastElementAndScale` 并同步更新 scale 元数据。

这两个操作在硬件命令 ISA 中应当是两个不同 opcode。

---

# 10. OpenFHE 的自动 scaling 行为

OpenFHE 支持多种 scaling technique，例如：

* `FIXEDMANUAL`
* `FIXEDAUTO`
* `FLEXIBLEAUTO`
* `FLEXIBLEAUTOEXT`
* `COMPOSITESCALINGAUTO`
* `COMPOSITESCALINGMANUAL`
* `NORESCALE`

在自动模式下，不宜简单理解为：

> 每次 `EvalMult` 返回前都立即 rescale。

更准确的理解是 **lazy rescaling**：

1. 首次乘法可能产生 `noiseScaleDeg = 2`；
2. 下一次乘法、平方、常数乘法或某些对齐操作之前；
3. OpenFHE 检查 degree/level；
4. 必要时执行 `ModReduceInternalInPlace`；
5. 再进行下一步计算。

例如 CKKS 的标量乘法路径中，如果当前 `noiseScaleDeg == 2`，自动模式会先 rescale，再进行标量乘。

两个密文参与加法或乘法时，`AdjustLevelsAndDepthInPlace` 会根据双方的：

* level
* scale degree
* scaling factor
* composite degree

插入常数修正、LevelReduce 或 ModReduce。

因此加速器的 command processor 不能只看 tower 数，还必须读取并更新 CKKS metadata。

---

# 11. Rotation / Automorphism

CKKS 槽旋转不是数组地址旋转，而是环自同构：

[
\sigma_k:a(X)\mapsto a(X^k)
\pmod{X^N+1}
]

适当选择 (k) 可对应槽向左或向右旋转。

---

## 11.1 为什么 rotation 需要 key switching

对密文应用 automorphism 后：

[
(c_0(X^k),c_1(X^k))
]

它对应的 secret 也变成：

[
s(X^k)
]

而不是原 secret (s(X))。

因此必须使用 rotation evaluation key 消除 secret mismatch。

OpenFHE 的普通 automorphism 路径要求输入已经 relinearized 为两个分量，然后：

```text
KeySwitch
    │
    ▼
AutomorphismTransform(c0)
AutomorphismTransform(c1)
```

`AutomorphismTransform` 在 NTT 域主要表现为：

* index permutation；
* 某些约定下附带符号/指数映射。

OpenFHE 通过 `PrecomputeAutoMap` 预计算映射表。

---

## 11.2 Fast rotation / Hoisting

当同一密文需要旋转多个不同步长时，最昂贵的 digit decomposition 可以共享。

OpenFHE 提供：

```cpp
EvalFastRotationPrecompute(ciphertext)
```

它对 (c_1) 预先执行 key-switch digit decomposition。

随后多个：

```cpp
EvalFastRotation(..., digits)
```

复用同一组 digits，只重新执行：

* evaluation-key MAC；
* mod-down；
* automorphism permutation。

硬件调度中应将：

```text
HOIST ciphertext
ROTATE_HOISTED r1
ROTATE_HOISTED r2
ROTATE_HOISTED r3
...
```

作为显式数据流，而不是把每个 rotation 都独立执行完整 key switching。

---

# 12. 一个完整算例的数据流

考虑：

[
y=x^2+\operatorname{Rot}(x,1)\cdot w
]

其中 (x) 是 ciphertext，(w) 是 plaintext。

---

## 12.1 编码和加密

```text
x vector
→ Special-IFFT
→ ×Δ
→ round
→ RNS encode
→ NTT
→ Encrypt
→ ctX=(x0,x1), degree=1, level=0

w vector
→ Encode at compatible level/scale
→ ptW
```

---

## 12.2 计算 (x^2)

```text
ctX=(x0,x1)
    │
    ▼
Raw square:
d0 = x0*x0
d1 = 2*x0*x1
d2 = x1*x1
    │
    ▼
Hybrid KeySwitch(d2)
    │
    ▼
ctSquare=(d0+u0,d1+u1)
degree≈2
scale≈Δ²
```

---

## 12.3 计算旋转

```text
ctX
 │
 ├── digit decomposition / ModUp
 ├── rotation-key MAC
 ├── ModDown
 └── automorphism permutation
 ▼
ctRot = Rot(ctX,1)
degree=1
scale≈Δ
```

---

## 12.4 乘 plaintext (w)

```text
ctRot=(r0,r1)
ptW=p
 │
 ▼
(r0*p, r1*p)
degree≈2
scale≈Δ²
```

---

## 12.5 相加

此时两条支路大致都是：

```text
degree = 2
scale  ≈ Δ²
level  = 0
```

所以通常可以直接逐点相加：

[
ct_y=ct_{\mathrm{Square}}+ct_{\mathrm{RotW}}
]

若某条路径已经 rescale，OpenFHE 会先执行 scale/level alignment。

---

## 12.6 后续使用

如果后面还要继续乘法，自动模式通常会先执行：

```text
ModReduce:
degree 2 → degree 1
level l → level l+1
towers L → L-compositeDegree
scale Δ² → 约 Δ
```

最后：

```text
Decrypt
→ coefficient format
→ CRT interpolate
→ centered lift
→ 除 scalingFactor
→ Special-FFT
→ y slots
```

---

# 13. CKKS Bootstrapping

OpenFHE 当前 CKKS bootstrapping 要求 Hybrid key switching。

它的目标是把低 level 密文恢复为拥有更多模数 tower 的密文，同时保持近似消息。

主要数据流为：

```text
低 level ciphertext
        │
        ▼
1. Scale normalization / Modulus Raise
        │
        ▼
2. CoeffToSlots
   同态线性变换：
   rotation + plaintext multiplication + addition
        │
        ▼
3. Approximate Modular Reduction
   用 Chebyshev 多项式近似周期函数
   + double-angle iterations
        │
        ▼
4. SlotsToCoeffs
   逆同态线性变换
        │
        ▼
5. Scale correction
        │
        ▼
高 level refreshed ciphertext
```

---

## 13.1 Modulus raising

输入可能只剩很少 Q tower。OpenFHE：

1. 先把 scale degree 降到合适状态；
2. 调整 ciphertext scale；
3. 把 ciphertext 扩展到更大的 RNS basis；
4. 或从低 level tower 构造 raised ciphertext。

这一步不是普通 key-switch ModUp，而是 bootstrapping 输入的 modulus lifting。

---

## 13.2 CoeffToSlots

它不是普通 CKKS plaintext decode，而是：

> 在密文上同态计算一个 FFT 类线性变换。

典型实现包含大量：

* rotation；
* plaintext diagonal multiplication；
* ciphertext addition；
* BSGS 或 collapsed FFT 分解。

OpenFHE 在 setup 阶段预计算这些线性变换所需的 plaintext diagonals 和 rotation group。

---

## 13.3 Approximate modular reduction

需要近似计算：

[
x\bmod 1
]

或等价周期映射。

OpenFHE 使用：

* Chebyshev series；
* 正弦类近似；
* double-angle iterations。

代码会分别对实部和虚部路径执行 polynomial evaluation，再重新组合。

这部分大量使用：

* ciphertext multiplication；
* relinearization；
* rescale；
* constant multiplication。

---

## 13.4 SlotsToCoeffs

随后执行逆线性变换，把 slot-domain 密文恢复到标准 coefficient representation。

OpenFHE 的 fully packed 路径可概括为：

```text
ModReduce
→ CoeffToSlots
→ conjugation split
→ Chebyshev modular reduction
→ double angle
→ recombination
→ SlotsToCoeffs
```

稀疏 packing 路径还会先执行 partial sum rotations。

---

## 13.5 两次迭代 bootstrapping

OpenFHE 支持 1 或 2 次迭代。两次迭代模式大致是：

1. bootstrap 原密文；
2. 估计 bootstrap 输出与原密文之间的误差；
3. 对误差再 bootstrap；
4. 从第一次结果中减去 refreshed error；
5. 得到更高精度结果。

---

# 14. 面向加速器的 kernel 划分

一个适合 OpenFHE CKKS 的硬件 datapath 至少需要以下模块。

## 14.1 Modular vector unit

支持：

[
a+b\bmod q
]

[
a-b\bmod q
]

[
a\cdot b\bmod q
]

[
a\cdot b+c\bmod q
]

最好支持 lazy reduction 范围，例如：

[
[0,2q),[0,4q)
]

减少每级蝶形和 MAC 后的完整 reduction 次数。

---

## 14.2 NTT/INTT engine

支持：

* 每个 (q_i) 不同的 root table；
* forward/inverse negacyclic NTT；
* 多种 (N)；
* 每个 tower 的 modulus 和 Barrett/Montgomery 常量；
* bit-reversed 或 natural-order 接口。

几乎所有高成本操作都依赖 NTT：

* encode 后格式转换；
* rescale last limb；
* key-switch basis extension；
* ModDown；
* bootstrapping。

---

## 14.3 Pointwise multiplication/MAC engine

服务于：

* ciphertext-plaintext multiply；
* ciphertext-ciphertext raw multiply；
* evaluation-key inner product；
* polynomial evaluation；
* linear-transform diagonal multiplication。

建议支持：

```text
out = a*b
out = a*b + c
out0 += digit*keyB
out1 += digit*keyA
```

双输出 key-switch MAC 尤其适合共享 digit 读带宽。

---

## 14.4 RNS basis-conversion engine

这是区别于普通 NTT 加速器的关键模块。

需要覆盖：

* `ApproxSwitchCRTBasis`
* `ApproxModUp`
* `ApproxModDown`
* rescale correction
* modulus switching
* CRT interpolation 的相关子操作

典型形式是对每个 coefficient：

[
y_j
===

\sum_i x_i C_{i,j}
\bmod p_j
]

这要求同时访问多个 source towers。

---

## 14.5 Automorphism/permutation engine

输入：

```text
tower[N]
```

输出：

```text
permuted_tower[N]
```

映射依赖：

* ring dimension；
* automorphism index；
* OpenFHE 的 NTT index convention。

它可以作为：

* 独立 permutation network；
* DMA scatter/gather；
* NTT 写回地址生成器。

最理想的是在写回 scratchpad 时完成 permutation，避免额外完整内存遍历。

---

## 14.6 Scratchpad 与 DMA

建议支持两种访问视图。

### Tower-major

```text
[component][tower][index]
```

适合：

* NTT；
* pointwise multiplication；
* automorphism；
* tower streaming。

### Coefficient-striped across towers

```text
[component][index][tower]
```

适合：

* basis conversion；
* ModDown；
* CRT cross-tower computation。

完全做物理 transpose 成本很高，更合理的是：

* 多 bank scratchpad；
* tower-interleaved bank mapping；
* 可编程 stride；
* basis conversion 期间并行读取多个 tower。

---

# 15. 粗略计算量和存储量

设：

* ring dimension (N)
* 当前 Q tower 数 (L)
* P tower 数 (K)
* Hybrid digit 数 (d)
* 64-bit residue

## 普通两分量密文

存储量约为：

[
2LN\cdot 8\ \text{bytes}
]

例如：

[
N=2^{16},\quad L=20
]

则一个密文约为：

[
2\times20\times65536\times8
\approx20\ \mathrm{MiB}
]

还未计对象和对齐开销。

## Hybrid evaluation key

粗略为：

[
2d(L+K)N\cdot 8\ \text{bytes}
]

假设：

[
d=4,\quad L+K=30,\quad N=2^{16}
]

单组 evaluation key 约为：

[
120\ \mathrm{MiB}
]

而 rotation 通常需要多组不同 automorphism index 的 key。

所以在实际系统中：

> evaluation-key 调度和缓存策略通常比 ciphertext 缓存更重要。

---

# 16. 加速优先级

通常优先级可以按以下顺序安排。

## 第一优先级：Hybrid key switching

包括：

* digit decomposition；
* basis extension；
* evaluation-key MAC；
* ApproxModDown。

它同时占用 NTT、RNS 和 memory bandwidth。

## 第二优先级：Rotation hoisting

Bootstrapping、矩阵乘、卷积和线性变换都包含大量 rotations。复用 `EvalFastRotationPrecompute` 的 digits 能显著降低重复 ModUp 成本。

## 第三优先级：NTT/INTT

尤其是：

* 多 tower 并行；
* 多 modulus context 快速切换；
* 与 pointwise MAC 融合。

## 第四优先级：Rescale 和 basis conversion

它们比普通 pointwise arithmetic 更复杂，并且容易受跨 tower 带宽限制。

## 第五优先级：普通加法和 ct-pt multiply

这两类 kernel 简单，通常不是整体瓶颈，但适合与其他阶段融合。

---

# 17. 推荐的融合方式

## 17.1 Raw multiplication 融合

对普通 2×2 乘法：

```text
读 a0,a1,b0,b1 一次
同时累积 d0,d1,d2
```

避免四次独立遍历。

OpenFHE 软件代码使用 4 次 pointwise product；硬件也可研究 Karatsuba：

[
d_1=(a_0+a_1)(b_0+b_1)-d_0-d_2
]

将模乘从 4 次降到 3 次，但会增加加减、动态范围和 reduction 压力。要与具体模乘吞吐和带宽模型比较，不一定总是更优。

---

## 17.2 Key-switch 双输出 MAC

一次读取：

```text
digit[j][tower][k]
```

同时计算：

```text
out0 += digit * Bkey
out1 += digit * Akey
```

digit 数据只读一次。

---

## 17.3 Hoisted rotations

对同一密文的多次 rotation：

```text
一次 DigitDecompose + ModUp
→ 多组 EvalKey MAC
→ 多组 Automorphism
```

这是 bootstrapping linear transform 的核心优化。

---

## 17.4 Rescale pipeline

```text
last tower INTT
    │
    ▼
coefficient stream broadcast
    │
    ├── SwitchModulus to q0 → correction → NTT/add
    ├── SwitchModulus to q1 → correction → NTT/add
    └── ...
```

可以把最后 tower 的 coefficient stream 复用于所有剩余 towers。

---

## 17.5 Automorphism 与写回融合

将 automorphism index map 直接用作：

* scratchpad 写地址；
* DMA scatter 地址；
* NTT 输出写回地址。

这样避免先写入、再读出、再 permutation。

---

# 18. 与 OpenFHE 对接时最容易出错的地方

## 18.1 NTT convention

必须完全匹配 OpenFHE 的：

* root of unity；
* inverse root；
* precon constants；
* negacyclic twist；
* index ordering；
* bit reversal；
* lazy-reduction范围。

“数学上等价”的 NTT 如果排列不同，直接返回 OpenFHE 会得到错误结果。

---

## 18.2 Tower 顺序

OpenFHE rescale 删除的是：

```text
GetElementAtIndex(last)
```

即当前参数链中的最后 tower。

硬件内部不能随意重排 tower，除非 metadata 和所有预计算表一起重映射。

---

## 18.3 Lower-level key switching

密文已经下降到 (Q_l) 时，evaluation key 可能仍按完整 QP 保存。

OpenFHE fast key-switch core 使用 `delta` 对 evaluation-key tower index 做偏移，使当前 (Q_lP) 对应到完整 key 中正确的 Q/P 部分。

这是硬件 key-address generator 的典型 bug 来源。

---

## 18.4 Scale 元数据

即使模整数数据计算正确，只要：

* `level`
* `noiseScaleDeg`
* `scalingFactor`

更新错误，后续 OpenFHE 的 alignment 会做错误的常数乘法或 rescale。

建议硬件返回结果时同时生成 metadata transaction，而不是由 Host 根据 opcode 猜测。

---

## 18.5 Composite degree

当 `compositeDegree > 1`：

* 一次逻辑 rescale 删除多个 prime；
* scale degree 只下降 1；
* level 字段可能增加多个物理 tower；
* bootstrapping 和 alignment 都使用 composite-degree 单位。

---

## 18.6 Automorphism index

用户传入的 rotation step 不是直接的多项式指数 (k)。

OpenFHE 会通过：

```cpp
FindAutomorphismIndex2nComplex(index, M)
```

得到真正的 automorphism index，再用 `PrecomputeAutoMap` 生成 permutation map。

---

## 18.7 Sparse packing

当：

[
S<N/2
]

槽在 embedding 中带有 gap。Rotation、bootstrapping partial sum 和 CoeffToSlots 的数据流都与满槽情况不同。

---

# 19. OpenFHE 源码调用链地图

```text
参数生成
src/pke/lib/scheme/ckksrns/
    ckksrns-parametergeneration.cpp

CKKS Encode / Decode
src/pke/lib/encoding/
    ckkspackedencoding.cpp

KeyGen / Encrypt / DecryptCore
src/pke/lib/schemebase/
    base-pke.cpp

CKKS Decrypt wrapper
src/pke/lib/scheme/ckksrns/
    ckksrns-pke.cpp

RNS 层的 Add / Mult / level alignment
src/pke/lib/schemerns/
    rns-leveledshe.cpp

CKKS scale / ModReduce / level adjustment
src/pke/lib/scheme/ckksrns/
    ckksrns-leveledshe.cpp

Raw multiplication / relinearization / automorphism
src/pke/lib/schemebase/
    base-leveledshe.cpp

Hybrid KeySwitch
src/pke/lib/keyswitch/
    keyswitch-hybrid.cpp

DCRT pointwise arithmetic / rescale primitive
src/core/include/lattice/hal/default/
    dcrtpoly.h
    dcrtpoly-impl.h

CKKS Bootstrapping
src/pke/lib/scheme/ckksrns/
    ckksrns-fhe.cpp
```

---

# 20. 对加速器设计最核心的抽象

最终可以把 OpenFHE CKKS 归结为六类硬件操作：

[
\boxed{\text{NTT/INTT}}
]

[
\boxed{\text{RNS modular vector arithmetic}}
]

[
\boxed{\text{Pointwise multiply-accumulate}}
]

[
\boxed{\text{Cross-basis conversion}}
]

[
\boxed{\text{Automorphism permutation}}
]

[
\boxed{\text{Metadata-aware scheduling}}
]

其中：

* Add 是纯 modular vector op；
* ct-pt mult 是 pointwise multiply；
* ct-ct mult 是 3/4 路 pointwise multiply；
* relinearization 是 ModUp + key MAC + ModDown；
* rotation 是 key switch + permutation；
* rescale 是 last-limb INTT + cross-modulus correction + tower drop；
* bootstrapping 是大量 hoisted rotation、plaintext multiply、key switching 和 polynomial evaluation 的组合。

真正决定系统性能的通常不是单独一颗模乘器，而是：

> Q/P tower 数据组织、evaluation-key 带宽、NTT 与 basis conversion 之间的数据复用，以及 Host/OpenFHE metadata 的严格一致性。

下一步最实用的是选定一个实际参数集，例如 (N=2^{16})、scale 50–59 bits、给定 multiplicative depth 和 `numPartQ`，据此建立每个 OpenFHE operator 的 cycle、DRAM byte 和 scratchpad occupancy 模型。

[1]: https://github.com/openfheorg/openfhe-development/blob/main/src/pke/examples/README.md "https://github.com/openfheorg/openfhe-development/blob/main/src/pke/examples/README.md"
[2]: https://eprint.iacr.org/2016/421 "https://eprint.iacr.org/2016/421"

你说得对。刚才那版默认读者已经学过同态加密，顺序完全不适合零基础。

我们重新开始。**这一段只回答一个问题：CKKS 到底是干什么的。** 暂时不讲多项式、环、RNS、NTT、模数链和密钥切换。

---

# 第 1 段：CKKS 到底解决什么问题

普通加密只能保护数据。

例如你有一组数据：

```text
[1.2, 3.4, -0.5, 8.1]
```

普通加密后，会得到一堆看不懂的数据：

```text
密文
```

别人看不到原始数字。但问题是，别人通常也无法直接对密文做有意义的计算。

比如你希望服务器计算：

[
y=2x+3
]

普通加密通常需要：

```text
服务器拿到密文
→ 把数据解密
→ 计算 2x+3
→ 再加密
```

这意味着服务器必须看到明文。

CKKS 的目标是：

```text
数据保持加密
→ 服务器直接对密文计算
→ 最后由持有私钥的人解密结果
```

服务器在整个过程中不需要看到原始数据。

---

## 一个最简单的例子

假设原始数据是：

[
x=1.25
]

用户先加密：

```text
1.25
  │
  ▼
Encrypt
  │
  ▼
密文 Cx
```

服务器需要计算：

[
y=2x+3
]

它不解密，而是直接执行：

```text
Cy = Cx × 2 + 3
```

这里的 `Cx × 2` 和 `+ 3` 都是在密文上完成的。

最后用户解密：

```text
Cy
 │
 ▼
Decrypt
 │
 ▼
5.5000001
```

理论结果是：

[
2\times1.25+3=5.5
]

但 CKKS 解密出来的结果可能是：

```text
5.5000001
```

或者：

```text
5.4999998
```

所以 CKKS 处理的是：

> **加密状态下的近似数值计算。**

它适合：

* 机器学习推理；
* 统计计算；
* 信号处理；
* 向量和矩阵运算；
* 对少量误差不敏感的科学计算。

它不适合直接要求整数结果绝对精确的场景，例如某些计数、余额或精确数据库查询。

---

# 为什么结果不是完全精确的

计算机最终需要把小数转换成整数形式进行加密运算。

例如：

[
1.25
]

可以先放大 1000 倍：

[
1.25\times1000=1250
]

计算完成后再除以 1000。

这里的 `1000` 就是一个放大倍数。

CKKS 中通常把这个放大倍数叫作：

> **scale，缩放因子。**

例如：

```text
原始数：1.234567

乘 scale：
1.234567 × 1,000,000
= 1,234,567

转成整数：
1,234,567
```

但如果原始结果是：

```text
1,234,567.49
```

转换成整数时必须进行舍入：

```text
1,234,567
```

舍入就会产生一点误差。

因此 CKKS 的基本思想可以暂时理解成：

```text
小数
→ 放大
→ 舍入成整数
→ 加密计算
→ 解密
→ 再缩小
```

目前只需要记住：

[
\text{编码后的整数}
\approx
\text{原始小数}\times\text{scale}
]

不需要关心它之后如何进入多项式。

---

# CKKS 可以同时计算很多数字

CKKS 通常不会只加密一个数字，而是一次加密一组数字：

```text
[1.2, 3.4, -0.5, 8.1]
```

服务器执行一次密文加法，就可以同时作用在所有位置：

```text
原始数据：
[1.2, 3.4, -0.5, 8.1]

每个位置加 2：
[3.2, 5.4, 1.5, 10.1]
```

密文计算看起来像：

```text
密文 C
  │
  ▼
C + 2
  │
  ▼
新密文
```

解密后得到整组结果。

数组中的每一个位置，通常称为一个：

> **slot，槽位。**

可以把 slot 暂时理解为 SIMD 向量中的一个 lane：

```text
slot 0   slot 1   slot 2   slot 3
 1.2      3.4      -0.5      8.1
```

执行一次密文乘法：

```text
C × 10
```

逻辑效果是：

```text
[1.2, 3.4, -0.5, 8.1]
          × 10
[12, 34, -5, 81]
```

这也是 CKKS 加速器有价值的重要原因：一次密文操作可以对应大量并行槽位计算。

---

# 从项目角度看，CKKS 暂时只有四个阶段

```text
第一步：编码
把一组小数转换成适合加密的整数数据

第二步：加密
把编码后的数据变成密文

第三步：密文计算
直接在密文上做加法、乘法、旋转等操作

第四步：解密和解码
恢复出近似计算结果
```

完整数据流：

```text
小数向量
   │
   ▼
编码
   │
   ▼
可加密的数据
   │
   ▼
加密
   │
   ▼
密文
   │
   ▼
密文加法 / 密文乘法
   │
   ▼
结果密文
   │
   ▼
解密
   │
   ▼
解码
   │
   ▼
近似的小数结果
```

---

# 对加速器工作，目前只需要知道什么

这一阶段先把 CKKS 密文视为：

```text
两个非常长的整数数组
```

例如：

```text
Ciphertext
├── 数组 c0
└── 数组 c1
```

加法大致就是：

```text
输出 c0 = 输入A.c0 + 输入B.c0
输出 c1 = 输入A.c1 + 输入B.c1
```

当然，真实实现中这些数组还有更复杂的二维结构，整数计算也需要不断取模。

但是现在先不要展开。

这一段只建立三个概念：

1. **CKKS 允许在密文上计算近似小数。**
2. **一份密文通常装有很多 slot，可以并行处理一组数。**
3. **小数需要先乘 scale、变成近似整数，再参与加密计算。**

下一段只拆解一个问题：

> **一组小数是怎样经过 CKKS 编码，变成 OpenFHE 中的明文对象的。**

# 第 2 段：CKKS 编码——小数向量怎样变成“明文对象”

这一段只处理：

```text
小数向量
   │
   ▼
CKKS 编码
   │
   ▼
OpenFHE Plaintext
```

暂时不讨论加密。

---

## 1. 从一行 OpenFHE 代码开始

在 OpenFHE 中，通常这样创建 CKKS 明文：

```cpp
std::vector<double> x = {1.2, 3.4, -0.5, 8.1};

Plaintext ptxt = cc->MakeCKKSPackedPlaintext(x);
```

`MakeCKKSPackedPlaintext()` 可以接收实数向量，也可以接收复数向量。OpenFHE 会创建一个 `CKKSPackedEncoding` 对象，然后调用它的 `Encode()` 方法。([GitHub][1])

这里有三个对象：

```text
x
```

是程序中的普通小数数组。

```text
ptxt
```

是 OpenFHE 的 `Plaintext` 对象。

```text
cc
```

是 `CryptoContext`，可以暂时理解为：

> 保存 CKKS 参数并提供 CKKS 操作的总控制对象。

---

# 2. 编码不是加密

这是第一个必须分清的概念。

```text
编码 Encode
```

负责把用户数据转换成 CKKS 能处理的内部格式。

```text
加密 Encrypt
```

负责使用密钥隐藏数据。

因此：

```text
小数向量
   │
   ▼
Encode
   │
   ▼
编码后的明文
```

这个阶段的数据**仍然不是保密的**。

攻击者拿到编码后的明文，原则上可以反向解码出原数据。

真正的保密要等到：

```text
编码后的明文
   │
   ▼
Encrypt
   │
   ▼
密文
```

OpenFHE 的接口也明确把 Encode 和 Encrypt 作为两个独立步骤。([OpenFHE][2])

---

# 3. 为什么不能直接保存小数数组

我们希望输入：

```text
[1.2, 3.4, -0.5, 8.1]
```

以后能够进行逐位置运算。

例如两个向量相乘：

```text
[1.2, 3.4, -0.5, 8.1]
        ×
[2.0, 1.0,  4.0, 0.5]
```

希望结果是：

```text
[2.4, 3.4, -2.0, 4.05]
```

也就是：

```text
位置 0：1.2  × 2.0
位置 1：3.4  × 1.0
位置 2：-0.5 × 4.0
位置 3：8.1  × 0.5
```

但底层密码系统并不直接处理普通数组。

它处理的是一种叫作：

> **多项式**

的数据。

---

# 4. 多项式是什么

现在不需要学习抽象代数。

在项目中，可以先把多项式理解成：

> 一个固定长度的数字数组。

例如：

```text
[5, 2, 0, 7]
```

也可以写成：

[
5+2X+0X^2+7X^3
]

其中的 `X` 暂时只是位置标记：

```text
数组位置 0  →  常数项       5
数组位置 1  →  X 项         2X
数组位置 2  →  X² 项        0X²
数组位置 3  →  X³ 项        7X³
```

因此：

```text
多项式
```

在加速器的内存里，最终仍然表现为某种数字数组。

不要把它想成需要符号运算的软件对象。

---

# 5. 为什么不直接把 slot 写进多项式数组

最直接的想法是：

```text
slot 数据：
[1.2, 3.4, -0.5, 8.1]

乘 scale 并取整：
[1200, 3400, -500, 8100]

直接作为多项式系数：
[1200, 3400, -500, 8100]
```

这样保存当然可以。

但它有一个问题：

> 多项式乘法的结果，不等于数组逐位置乘法。

举一个小例子。

两个多项式：

[
A(X)=a_0+a_1X
]

[
B(X)=b_0+b_1X
]

相乘得到：

[
A(X)B(X)
========

a_0b_0
+
(a_0b_1+a_1b_0)X
+
a_1b_1X^2
]

可以看到，中间发生了交叉混合：

```text
a0 和 b1 相乘
a1 和 b0 相乘
```

而我们想要的 slot 乘法是：

```text
[a0, a1] × [b0, b1]
      ↓
[a0×b0, a1×b1]
```

不应该出现：

```text
a0×b1
a1×b0
```

所以不能简单地把 slot 直接放进多项式系数。

---

# 6. CKKS 增加了一个“打包变换”

CKKS 编码的核心任务是：

> 把 slot 数组重新排列、混合成一组多项式系数，使得后面的多项式运算对应 slot 运算。

暂时把这个过程叫作：

```text
打包变换
```

输入是：

```text
slot 向量
[1.2, 3.4, -0.5, 8.1]
```

经过打包变换后，可能得到类似：

```text
多项式系数
[3.05, -1.72, 2.65, 0.91, ...]
```

这里的数字只是示意，不是真实计算结果。

重要的是：

```text
编码前
```

每个数字具有直观的 slot 含义。

```text
编码后
```

每个多项式系数通常是多个 slot 混合后的结果。

因此你不能打开编码后的系数数组，然后期待看到：

```text
1.2
3.4
-0.5
8.1
```

---

# 7. 这个打包变换类似什么

它在计算结构上类似 FFT。

FFT 可以在两种表示之间转换：

```text
一组原始数据
    ⇄
一组变换后的数据
```

CKKS 编码使用的是针对其多项式结构设计的类似变换。

现阶段只需要记住方向：

```text
slot 数据
   │
   ▼
逆向打包变换
   │
   ▼
多项式系数
```

解码时做相反过程：

```text
多项式系数
   │
   ▼
正向解包变换
   │
   ▼
slot 数据
```

这里的“逆向”和“正向”只是变换方向，不代表解密或安全性。

---

# 8. 然后才使用 scale

打包变换产生的系数仍然可能是小数，例如：

```text
[3.05, -1.72, 2.65, 0.91]
```

但密码系统底层需要处理整数。

因此 CKKS 选择一个很大的缩放因子：

[
\Delta
]

希腊字母 `Δ` 读作 Delta。在 CKKS 中常用来表示 scale。

例如：

[
\Delta=1000
]

那么：

```text
3.05  × 1000 = 3050
-1.72 × 1000 = -1720
2.65  × 1000 = 2650
0.91  × 1000 = 910
```

得到整数：

```text
[3050, -1720, 2650, 910]
```

因此更准确的编码顺序是：

```text
slot 向量
   │
   ▼
打包变换
   │
   ▼
小数形式的多项式系数
   │
   ▼
乘 scale
   │
   ▼
舍入
   │
   ▼
整数形式的多项式系数
```

这比上一段中的简化描述更准确：

> CKKS 不是简单地对每个原始 slot 分别乘 scale；它先完成 slot 到多项式系数的变换，然后对系数进行缩放和舍入。

---

# 9. 舍入误差在这里第一次出现

假设某个变换后的系数是：

[
1.23456
]

scale 是：

[
1000
]

那么：

[
1.23456\times1000=1234.56
]

必须舍入成整数，例如：

[
1235
]

以后再除以 1000：

[
1235/1000=1.235
]

原值是：

[
1.23456
]

恢复值是：

[
1.235
]

二者之间存在：

[
0.00044
]

的误差。

这就是 CKKS 近似误差的第一个来源：

```text
浮点系数
→ 乘 scale
→ 舍入成整数
```

scale 越大，通常能保留越多小数精度；但 scale 也不能无限大，因为后面的密文运算空间是有限的。

这个限制后面讲密文乘法和 rescale 时再展开。

---

# 10. 一个 Plaintext 能装多少 slot

OpenFHE 会检查输入向量长度。

对于环维度 `N`，CKKS 最多通常可以容纳：

[
N/2
]

个 slot。

例如：

```text
N = 16
```

最多可以放：

```text
8 个 slot
```

OpenFHE 的 `MakeCKKSPackedPlaintext()` 也会检查输入向量长度不能超过 `ringDim / 2`。([GitHub][1])

这里第一次出现：

> **ring dimension，环维度**

当前只把它理解为：

> CKKS 底层多项式数组的固定长度。

例如：

```text
ring dimension N = 16
```

意味着底层多项式大致具有 16 个系数位置：

```text
[a0, a1, a2, ..., a15]
```

但只有：

```text
N / 2 = 8
```

个可用 CKKS slot。

为什么是除以 2，与复数结构有关，暂时不展开。

---

# 11. 实数在 CKKS 中怎样处理

CKKS 本身的 slot 可以保存复数。

复数写成：

[
a+bi
]

其中：

```text
a
```

是实部。

```text
b
```

是虚部。

例如：

[
3+2i
]

但大多数机器学习和普通数值项目使用实数。

实数：

[
1.2
]

可以看成：

[
1.2+0i
]

所以输入：

```cpp
std::vector<double>
```

时，可以理解为 OpenFHE 在内部把每个值视为虚部为零的复数。OpenFHE 同时提供 `vector<double>` 和 `vector<complex<double>>` 两类 CKKS 打包接口。([OpenFHE][3])

目前不需要计算复数。

只需要知道：

```text
CKKS slot 的一般形式：复数
你的常见使用形式：实数
```

---

# 12. 编码后的 OpenFHE Plaintext 包含什么

概念上，一个 CKKS `Plaintext` 至少需要保存两类信息。

第一类是主要数据：

```text
编码后的整数多项式
```

第二类是解释这些数据所需的附加信息：

```text
使用了多少 slot
scale 是多少
当前处于什么计算层级
输入被视为实数还是复数
```

这些附加信息通常称为：

> **metadata，元数据**

因此可以把 `Plaintext` 想成：

```text
Plaintext
├── 编码后的多项式数据
└── 元数据
    ├── slots
    ├── scale
    ├── level
    └── 数据类型
```

其中 `level` 暂时不要深入。

它与密文还能做多少次乘法有关，后面单独解释。

OpenFHE 的 CKKS 明文接口确实记录了 slot、level、scale/noise-scale degree 和 CKKS 数据类型等信息。([GitHub][1])

---

# 13. 完整编码数据流

现在可以把编码过程写完整：

```text
用户输入
[1.2, 3.4, -0.5, 8.1]
        │
        ▼
补齐未使用的 slot
[1.2, 3.4, -0.5, 8.1, 0, 0, ...]
        │
        ▼
打包变换
将 slot 重新混合为多项式系数
        │
        ▼
浮点多项式系数
[a0, a1, a2, ..., aN-1]
        │
        ▼
每个系数乘 scale
        │
        ▼
舍入
        │
        ▼
整数多项式系数
[A0, A1, A2, ..., AN-1]
        │
        ▼
附加 slots、scale、level 等元数据
        │
        ▼
OpenFHE Plaintext
```

其中只有第一行是用户直接认识的数据。

编码后的系数不能逐个解释为原始 slot。

---

# 14. 从加速器角度看这一阶段

编码通常在 CPU 端完成，因为：

* 编码只在数据进入系统时执行一次；
* 主要计算包含浮点运算和类似 FFT 的变换；
* 密文计算往往会重复执行很多次；
* 加速器的主要收益通常来自密文乘法、密钥切换、NTT 和模数转换。

因此一个常见系统结构是：

```text
Host CPU
├── 读取用户浮点数据
├── CKKS Encode
├── 创建 Plaintext
└── 调用 Encrypt
        │
        ▼
Accelerator
├── 保存密文
├── 密文加法
├── 密文乘法
├── rotation
└── key switching
```

编码也可以硬件化，但通常不是第一优先级。

---

# 这一段必须留下的结论

## 结论一

`Plaintext` 不是普通小数数组。

它是：

```text
经过 CKKS 编码的多项式数据 + 元数据
```

## 结论二

编码不是加密。

```text
Encode：改变数据表示
Encrypt：隐藏数据内容
```

## 结论三

CKKS 不能直接把 slot 写进多项式系数。

它需要一个类似 FFT 的打包变换，使后面的多项式计算具有 slot 并行效果。

## 结论四

编码的核心流水线是：

```text
slot
→ 打包变换
→ 乘 scale
→ 舍入
→ 整数多项式
```

下一段将只解释：

> **为什么一个大整数多项式，在 OpenFHE 中会被拆成很多个“小整数多项式”；也就是 OpenFHE `DCRTPoly` 最基础的数据结构。**

[1]: https://github.com/openfheorg/openfhe-development/blob/main/src/pke/include/cryptocontext.h?utm_source=chatgpt.com "openfhe-development/src/pke/include/cryptocontext.h at main · openfheorg/openfhe-development · GitHub"
[2]: https://openfhe-development.readthedocs.io/en/latest/sphinx_rsts/modules/pke/pke_encoding.html?utm_source=chatgpt.com "PKE Encoding documentation — OpenFHE documentation"
[3]: https://openfhe-development.readthedocs.io/en/latest/api/classlbcrypto_1_1CryptoContextImpl.html?highlight=Encrypt&utm_source=chatgpt.com "Template Class CryptoContextImpl — OpenFHE documentation"


# 第 3 段：OpenFHE 为什么把一个“大整数多项式”拆成很多份

上一段结束时，我们得到的是一个整数多项式：

```text
[A0, A1, A2, ..., A(N-1)]
```

这些整数来自：

```text
slot
→ 打包变换
→ 乘 scale
→ 舍入
```

现在的问题是：

> OpenFHE 为什么不直接保存这些整数，而要把它们拆成 `DCRTPoly`？

这一段只解释这个数据结构。暂时不讲 NTT。

---

## 1. CKKS 计算中的整数会变得非常大

假设编码后有一个数：

[
A=1{,}000{,}000
]

另一个数：

[
B=2{,}000{,}000
]

相乘后：

[
A\times B=2{,}000{,}000{,}000{,}000
]

一次乘法就从百万级变成万亿级。

而 CKKS 还要支持：

* 多次密文乘法；
* 加入随机噪声；
* 密钥切换；
* 其他中间运算。

因此，底层需要一个非常大的整数范围。

可以先把这个范围记作：

[
0,1,2,\ldots,Q-1
]

这里的 (Q) 是一个非常大的数。

---

## 2. “模 (Q)”是什么意思

如果只允许数字落在：

[
0\sim Q-1
]

那么计算结果超过 (Q-1) 后，就从头开始。

例如令：

[
Q=10
]

那么：

[
7+6=13
]

但在模 10 的系统中：

[
13\bmod 10=3
]

所以结果保存为：

[
3
]

可以把它想成只有 10 个刻度的表盘：

```text
0 1 2 3 4 5 6 7 8 9
```

从 7 向前走 6 步：

```text
7 → 8 → 9 → 0 → 1 → 2 → 3
```

最终停在 3。

这种计算叫作：

> **模运算，modular arithmetic。**

CKKS 底层的大多数整数运算，都是模某个大数进行的。

---

## 3. 为什么不能直接用一个巨大的 (Q)

假设：

[
Q
]

是一个 1000 位的整数。

那么每次计算都需要处理 1000 位宽的大整数：

```text
1000 位加法
1000 位乘法
1000 位取模
```

这对 CPU 和硬件加速器都很不方便。

硬件更擅长处理固定宽度整数，例如：

```text
32 位
64 位
```

所以工程上采用另一种方式：

> 不直接使用一个巨大的模数 (Q)，而是把它拆成多个较小的模数。

例如：

[
Q=q_0q_1q_2
]

其中：

```text
q0：约 50～60 位
q1：约 50～60 位
q2：约 50～60 位
```

真实 OpenFHE 参数中通常会有更多这样的模数。

每个小模数通常称为：

> **prime，质数模数。**

现在不需要深入“为什么一般选质数”，只需要知道它们适合后续计算。

---

# 4. 一个大整数怎样拆成多个小整数

假设我们要保存：

[
A=123
]

不用直接保存 123，而是选择两个小模数：

[
q_0=17
]

[
q_1=19
]

分别计算余数：

[
123\bmod17=4
]

因为：

[
123=17\times7+4
]

再计算：

[
123\bmod19=9
]

因为：

[
123=19\times6+9
]

所以 123 可以表示成：

```text
模 17 的余数：4
模 19 的余数：9
```

也就是：

[
123\longrightarrow(4,9)
]

以后不再直接操作 123，而是分别操作：

```text
在模 17 的世界中处理 4
在模 19 的世界中处理 9
```

---

## 5. 这样拆分之后还能做加法

假设：

[
A=123
]

[
B=100
]

A 的表示是：

[
A\rightarrow(4,9)
]

因为：

[
123\bmod17=4
]

[
123\bmod19=9
]

B 的表示是：

[
B\rightarrow(15,5)
]

因为：

[
100\bmod17=15
]

[
100\bmod19=5
]

现在分别相加。

模 17：

[
4+15=19
]

[
19\bmod17=2
]

模 19：

[
9+5=14
]

所以结果表示为：

[
(2,14)
]

而真正的整数结果是：

[
123+100=223
]

检查：

[
223\bmod17=2
]

[
223\bmod19=14
]

完全一致。

因此：

> 大整数加法，可以拆成多个互不依赖的小整数加法。

---

# 6. 乘法也可以这样拆

仍然令：

[
A=123,\qquad B=100
]

分别计算。

模 17：

[
4\times15=60
]

[
60\bmod17=9
]

模 19：

[
9\times5=45
]

[
45\bmod19=7
]

因此乘法结果表示为：

[
(9,7)
]

真正的结果是：

[
123\times100=12300
]

检查：

[
12300\bmod17=9
]

[
12300\bmod19=7
]

仍然一致。

这意味着：

```text
一个大整数乘法
```

可以转化为：

```text
多个小整数模乘法
```

而且这些小整数运算可以并行执行。

---

# 7. 这种表示方法叫 RNS

这种方法通常叫：

> **RNS，Residue Number System，余数数制。**

含义就是：

> 用一个数在多个模数下的余数，表示这个大数。

例如：

[
123
]

不用直接保存，而是保存：

[
(123\bmod17,\ 123\bmod19)
]

即：

[
(4,9)
]

每个模数对应一个独立的计算通道：

```text
通道 0：mod q0
通道 1：mod q1
通道 2：mod q2
...
```

从硬件角度看，它很像多个并行 lane。

---

# 8. 为什么这些余数能够代表原来的数

在前面的例子中：

[
q_0=17,\qquad q_1=19
]

它们的乘积是：

[
Q=17\times19=323
]

只要原始数限制在：

[
0\le A<323
]

那么它的两个余数：

[
(A\bmod17,\ A\bmod19)
]

就能唯一确定这个数。

例如：

[
123\rightarrow(4,9)
]

在 (0\sim322) 之间，不会有另一个数字也同时满足：

```text
模 17 余 4
模 19 余 9
```

这个性质来自：

> **中国剩余定理，Chinese Remainder Theorem，CRT。**

暂时不需要学习它的证明。

项目中只需要知道：

```text
大整数
        ↓ 拆分
多个小模数余数
        ↓ 重建
原来的大整数
```

只要数没有超出总范围 (Q)，这种拆分和重建就是可行的。

---

# 9. 现在把它扩展到多项式

上一段中的 CKKS 明文是一个多项式：

[
A(X)=A_0+A_1X+\cdots+A_{N-1}X^{N-1}
]

可以把它看成长度为 (N) 的数组：

```text
[A0, A1, A2, ..., A(N-1)]
```

现在对每个系数都进行 RNS 拆分。

假设：

```text
多项式系数：
[123, 100, 42, 7]
```

使用：

[
q_0=17,\qquad q_1=19
]

在模 17 下：

```text
123 mod 17 = 4
100 mod 17 = 15
42  mod 17 = 8
7   mod 17 = 7
```

得到：

```text
[4, 15, 8, 7]
```

在模 19 下：

```text
123 mod 19 = 9
100 mod 19 = 5
42  mod 19 = 4
7   mod 19 = 7
```

得到：

```text
[9, 5, 4, 7]
```

所以原来的一个大整数多项式：

```text
[123, 100, 42, 7]
```

被拆成两个小整数多项式：

```text
模 17：
[4, 15, 8, 7]

模 19：
[9, 5, 4, 7]
```

---

# 10. 每一个小模数多项式叫一个 tower

在 OpenFHE 中，每一个模数对应的一整条多项式数组，通常称为：

> **tower，塔。**

例如：

```text
Tower 0，模 q0：
[a0 mod q0, a1 mod q0, ..., a(N-1) mod q0]

Tower 1，模 q1：
[a0 mod q1, a1 mod q1, ..., a(N-1) mod q1]

Tower 2，模 q2：
[a0 mod q2, a1 mod q2, ..., a(N-1) mod q2]
```

所以一个 `DCRTPoly` 可以暂时理解成：

```text
DCRTPoly
├── Tower 0：模 q0 的多项式
├── Tower 1：模 q1 的多项式
├── Tower 2：模 q2 的多项式
└── ...
```

每个 tower 都有 (N) 个元素。

---

# 11. 一个小型 DCRTPoly 长什么样

假设：

```text
N = 4
模数数量 = 3
```

那么逻辑数据结构是：

```text
DCRTPoly
│
├── q0 tower
│   ├── coefficient 0
│   ├── coefficient 1
│   ├── coefficient 2
│   └── coefficient 3
│
├── q1 tower
│   ├── coefficient 0
│   ├── coefficient 1
│   ├── coefficient 2
│   └── coefficient 3
│
└── q2 tower
    ├── coefficient 0
    ├── coefficient 1
    ├── coefficient 2
    └── coefficient 3
```

可以写成二维数组：

```text
              系数位置
           0    1    2    3

q0 tower  [·,   ·,   ·,   ·]
q1 tower  [·,   ·,   ·,   ·]
q2 tower  [·,   ·,   ·,   ·]
```

从加速器角度，可以近似看成：

```text
DCRTPoly[tower][coefficient]
```

其中：

* `tower` 表示使用哪个模数；
* `coefficient` 表示多项式中的哪个位置。

---

# 12. 为什么它适合并行硬件

不同 tower 之间基本可以独立计算。

例如多项式加法：

```text
输出 Tower 0 = 输入 A Tower 0 + 输入 B Tower 0 mod q0
输出 Tower 1 = 输入 A Tower 1 + 输入 B Tower 1 mod q1
输出 Tower 2 = 输入 A Tower 2 + 输入 B Tower 2 mod q2
```

它们之间通常不需要互相等待。

所以可以采用：

```text
模数计算单元 0 → 处理 q0
模数计算单元 1 → 处理 q1
模数计算单元 2 → 处理 q2
```

或者只有一个计算单元，循环处理：

```text
先处理 q0
再处理 q1
再处理 q2
```

也可以采用中间方案：

```text
4 个计算单元
每次并行处理 4 个 tower
```

这是加速器设计中的重要并行维度。

---

# 13. 负数怎样保存

CKKS 编码后的系数可能是负数。

例如：

[
-5
]

但每个 tower 中通常只保存：

[
0\sim q_i-1
]

因此负数使用模数中的等价表示。

模 17 时：

[
-5\bmod17=12
]

因为：

[
-5+17=12
]

模 19 时：

[
-5\bmod19=14
]

因此：

[
-5
]

在两个 tower 中表示为：

[
(12,14)
]

也就是说：

```text
原始含义：-5

q0 = 17 tower 中保存：12
q1 = 19 tower 中保存：14
```

看到 12 或 14 时，不能单独判断它代表正数还是负数。

必须结合完整的模数范围和解码规则。

---

# 14. OpenFHE 中的 DCRTPoly 暂时怎样理解

目前可以把 OpenFHE 的 `DCRTPoly` 理解成：

> 同一个多项式，在多个小模数下的并行表示。

逻辑结构：

```text
一个多项式
[A0, A1, ..., A(N-1)]
          │
          ▼
按 q0 取模
按 q1 取模
按 q2 取模
...
          │
          ▼
DCRTPoly
├── q0 tower
├── q1 tower
├── q2 tower
└── ...
```

它不是多个不同的多项式。

这些 tower 都是在表示**同一个大模数多项式**。

---

# 15. (Q)、(q_i) 和 tower 的关系

现在把符号整理一下。

## (q_i)

一个小模数。

例如：

[
q_0,\ q_1,\ q_2
]

每个通常适合由机器字宽处理。

## (Q)

所有小模数的乘积：

[
Q=q_0q_1q_2\cdots
]

它代表总的大整数范围。

## tower

多项式在某一个 (q_i) 下的表示。

所以：

```text
q0 → Tower 0
q1 → Tower 1
q2 → Tower 2
```

---

# 16. 一个 CKKS Plaintext 的底层形状

上一段中，我们把 Plaintext 简化为：

```text
Plaintext
├── 编码后的多项式
└── 元数据
```

现在可以再展开一层：

```text
Plaintext
│
├── DCRTPoly
│   ├── q0 tower：[N 个小整数]
│   ├── q1 tower：[N 个小整数]
│   ├── q2 tower：[N 个小整数]
│   └── ...
│
└── 元数据
    ├── slots
    ├── scale
    ├── level
    └── 其他信息
```

所以在内存中，核心数据量近似为：

[
N\times L
]

个小整数。

其中：

* (N)：每个多项式的长度；
* (L)：当前模数，也就是 tower 的数量。

如果：

[
N=16
]

并且：

[
L=3
]

那么一个 DCRTPoly 有：

[
16\times3=48
]

个小整数元素。

---

# 17. `level` 与 tower 数量的初步关系

上一段提到 Plaintext 和 Ciphertext 都可能记录一个：

> `level`

现在只给出直观解释。

开始计算时，可能有：

```text
q0, q1, q2, q3, q4
```

共 5 个 tower。

随着 CKKS 乘法继续进行，系统可能逐渐丢掉末尾的模数：

```text
开始：
q0, q1, q2, q3, q4

之后：
q0, q1, q2, q3

再之后：
q0, q1, q2
```

所以：

> level 可以暂时理解为计算已经消耗了多少层模数资源。

这也是为什么 CKKS 只能进行有限次数的连续乘法。

具体为什么乘法会消耗 tower，等讲到 rescale 时再解释。

---

# 18. 本段完整数据流

把上一段和这一段连起来：

```text
小数 slot
[1.2, 3.4, -0.5, 8.1]
        │
        ▼
打包变换
        │
        ▼
浮点多项式系数
        │
        ▼
乘 scale 并舍入
        │
        ▼
大整数多项式
[A0, A1, ..., A(N-1)]
        │
        ▼
分别对 q0、q1、q2... 取模
        │
        ▼
DCRTPoly
├── q0 tower
├── q1 tower
├── q2 tower
└── ...
```

---

# 从加速器角度必须留下的结论

## 结论一

`DCRTPoly` 不是一个一维数组，而是逻辑上的二维数组：

```text
DCRTPoly[tower][coefficient]
```

## 结论二

每个 tower 使用不同的模数：

```text
Tower 0 使用 q0
Tower 1 使用 q1
Tower 2 使用 q2
```

因此每个 tower 的模加、模乘参数可能不同。

## 结论三

不同 tower 可以并行计算。

这是 CKKS 加速器最直接的并行来源之一。

## 结论四

所有 tower 共同表示同一个大整数多项式。

它们不是不同的 slot，也不是不同的密文。

## 结论五

随着计算层级下降，tower 数量通常会减少。

因此密文的数据尺寸和计算量也会随 level 变化。

---

下一段只解释一个问题：

> **每个 tower 中的多项式，为什么还要在“系数形式”和“NTT 形式”之间切换；以及 NTT 到底解决了什么性能问题。**


# 第 4 段：为什么每个 tower 还要在“系数形式”和“NTT 形式”之间切换

上一段中，一个 `DCRTPoly` 被拆成多个 tower：

```text
DCRTPoly
├── q0 tower
├── q1 tower
├── q2 tower
└── ...
```

每个 tower 都是一条长度为 (N) 的数组：

```text
[a0, a1, a2, ..., a(N-1)]
```

这一段只回答：

> 为什么 OpenFHE 不一直用这条数组直接计算，而要把它转换成 NTT 形式？

核心原因只有一个：

> **直接做多项式乘法太慢。**

---

## 1. 先区分两种“乘法”

假设有两个长度为 4 的数组：

```text
A = [a0, a1, a2, a3]
B = [b0, b1, b2, b3]
```

### 第一种：逐位置乘法

逐位置乘法是：

```text
[a0×b0, a1×b1, a2×b2, a3×b3]
```

每个位置只和相同位置相乘。

这只需要 4 次乘法。

---

### 第二种：多项式乘法

把数组看成多项式：

[
A(X)=a_0+a_1X+a_2X^2+a_3X^3
]

[
B(X)=b_0+b_1X+b_2X^2+b_3X^3
]

相乘时，每一项都要和另一边的每一项相乘：

```text
a0 要乘 b0、b1、b2、b3
a1 要乘 b0、b1、b2、b3
a2 要乘 b0、b1、b2、b3
a3 要乘 b0、b1、b2、b3
```

总共需要：

[
4\times4=16
]

次小整数乘法。

如果多项式长度是 (N)，直接算法大约需要：

[
N^2
]

次乘法。

---

## 2. CKKS 中需要的是多项式乘法

密文中的每个组件都是多项式。

例如一个密文暂时可以写成：

```text
Ciphertext
├── c0：一个 DCRTPoly
└── c1：一个 DCRTPoly
```

当两个密文相乘时，底层会频繁执行：

```text
多项式 × 多项式
```

不是普通的数组逐位置乘法。

因此，如果每个多项式有：

[
N=65{,}536
]

个元素，直接乘法需要的乘法数量约为：

[
65{,}536^2
]

也就是大约 43 亿次。

这只是：

* 一个 tower；
* 一次多项式乘法。

实际密文通常还有多个 tower，并且一次密文乘法需要执行多个多项式乘法。

所以直接算法基本不可接受。

---

# 3. NTT 的作用

NTT 的全称是：

> **Number Theoretic Transform，数论变换。**

现在不要考虑它的数学推导。

项目上只需要把它理解成一个数据转换器：

```text
普通多项式数组
        │
        ▼
       NTT
        │
        ▼
另一种表示形式的数组
```

转换后的数组仍然有 (N) 个元素。

它没有压缩数据，也没有改变这个多项式本身表达的信息。

它只是换了一种表示方法。

---

## 4. 换表示后，乘法会变简单

在普通表示中：

```text
多项式乘法
```

需要大量交叉相乘。

但把两个多项式都转换到 NTT 形式后，多项式乘法可以变成：

```text
逐位置乘法
```

也就是：

```text
A_NTT = NTT(A)
B_NTT = NTT(B)
```

然后计算：

```text
C_NTT[i] = A_NTT[i] × B_NTT[i] mod q
```

对每个位置分别执行：

```text
位置 0：A_NTT[0] × B_NTT[0]
位置 1：A_NTT[1] × B_NTT[1]
位置 2：A_NTT[2] × B_NTT[2]
...
```

最后需要普通多项式系数时，再执行逆变换：

```text
C = INTT(C_NTT)
```

其中：

> `INTT` 是 inverse NTT，也就是逆 NTT。

完整过程：

```text
普通形式 A ──NTT──► A_NTT
                       │
                       ├──逐位置乘法──► C_NTT
                       │
普通形式 B ──NTT──► B_NTT
                                      │
                                      ▼
                                    INTT
                                      │
                                      ▼
                                普通形式 C
```

---

# 5. 为什么这样会更快

NTT 本身不是免费操作。

一次长度为 (N) 的 NTT，大约需要：

[
N\log_2N
]

级别的操作。

因此一次完整乘法大约是：

```text
一次 NTT(A)
一次 NTT(B)
N 次逐位置乘法
一次 INTT
```

总复杂度大约是：

[
N\log N
]

而不是：

[
N^2
]

例如：

[
N=65{,}536=2^{16}
]

那么：

[
\log_2N=16
]

NTT 的工作量大致与：

[
65{,}536\times16
]

同一个数量级。

它远小于：

[
65{,}536^2
]

---

# 6. “系数形式”是什么意思

前面我们一直把多项式写成：

[
A(X)=a_0+a_1X+\cdots+a_{N-1}X^{N-1}
]

对应数组：

```text
[a0, a1, a2, ..., a(N-1)]
```

这种表示叫：

> **系数形式，coefficient format。**

因为数组中的每个元素就是多项式的一个系数。

例如：

```text
[5, 2, 0, 7]
```

表示：

[
5+2X+0X^2+7X^3
]

系数形式适合：

* 理解多项式；
* 从 RNS 恢复大整数；
* 执行部分模数转换；
* 解密后的最终解码。

但它不适合高速多项式乘法。

---

# 7. “NTT 形式”是什么意思

对系数数组执行 NTT：

```text
[a0, a1, ..., a(N-1)]
          │
          ▼
         NTT
          │
          ▼
[A0, A1, ..., A(N-1)]
```

转换后的：

```text
[A0, A1, ..., A(N-1)]
```

叫：

> **NTT 形式。**

OpenFHE 中也经常称为：

> **evaluation format，求值形式。**

这里的 `evaluation` 不代表“执行同态计算”。

它的含义更接近：

> 用多项式在一组特殊位置上的取值来表示多项式。

但你目前不需要知道这些特殊位置是什么。

只需要知道：

```text
系数形式：
数组元素是多项式系数

NTT 形式：
数组元素是经过 NTT 变换后的值
```

两者表示的是同一个多项式。

---

# 8. 不能混用两种形式

假设：

```text
A 处于系数形式
B 处于 NTT 形式
```

那么不能直接执行：

```text
A[i] × B[i]
```

因为两个数组中相同下标的元素，含义不同。

可以类比为：

```text
A 用的是时域表示
B 用的是频域表示
```

直接逐位置相乘没有预期意义。

所以运算前必须保证格式一致：

```text
系数形式 + 系数形式
```

或者：

```text
NTT 形式 + NTT 形式
```

乘法通常要求：

```text
NTT 形式 × NTT 形式
```

---

# 9. 加法不一定需要 NTT

多项式加法在系数形式下很简单：

```text
C[i] = A[i] + B[i] mod q
```

在 NTT 形式下也同样可以逐位置执行：

```text
C_NTT[i] = A_NTT[i] + B_NTT[i] mod q
```

这是因为 NTT 是一种线性变换。

目前不需要理解“线性”的严格定义。

只需知道：

> 两个多项式只要处于相同格式，加法都可以逐元素完成。

所以：

```text
系数形式：
加法容易，乘法困难

NTT 形式：
加法容易，乘法也容易
```

这就是 OpenFHE 通常尽量让密文保持在 NTT 形式的原因。

---

# 10. OpenFHE 中的两个格式名称

在 OpenFHE 代码中，经常会看到：

```cpp
Format::COEFFICIENT
```

表示：

```text
系数形式
```

以及：

```cpp
Format::EVALUATION
```

表示：

```text
NTT 形式
```

还可能看到：

```cpp
poly.SetFormat(Format::EVALUATION);
```

它的概念含义是：

```text
当前多项式不是 NTT 形式
        │
        ▼
执行必要的格式转换
        │
        ▼
变成 NTT 形式
```

反方向则是：

```cpp
poly.SetFormat(Format::COEFFICIENT);
```

概念上相当于执行 INTT。

---

# 11. 每个 tower 要独立执行 NTT

回到 `DCRTPoly`：

```text
DCRTPoly
├── q0 tower
├── q1 tower
├── q2 tower
└── ...
```

每个 tower 使用不同模数：

```text
Tower 0：mod q0
Tower 1：mod q1
Tower 2：mod q2
```

因此每个 tower 都要独立进行 NTT：

```text
q0 tower ──NTT mod q0──► q0 NTT tower

q1 tower ──NTT mod q1──► q1 NTT tower

q2 tower ──NTT mod q2──► q2 NTT tower
```

不能把不同 tower 混在一次 NTT 中计算。

逻辑上：

```text
for each tower i:
    output[i] = NTT(input[i], modulus = qi)
```

所以 NTT 的输入形状仍然可以看成：

```text
DCRTPoly[tower][index]
```

NTT 沿着：

```text
index
```

这一维进行。

---

# 12. 每个 tower 的 NTT 参数不同

因为不同 tower 使用不同的模数：

[
q_0,q_1,q_2,\ldots
]

所以每个 tower 的 NTT 需要自己的一组常量。

这些常量通常提前计算好，存放在参数表中。

从加速器角度，可以暂时理解为：

```text
Tower 0
├── modulus q0
└── NTT 常量表 0

Tower 1
├── modulus q1
└── NTT 常量表 1

Tower 2
├── modulus q2
└── NTT 常量表 2
```

这些 NTT 常量通常称为：

> **twiddle factors，旋转因子。**

现在不需要理解它们怎样推导。

只需要知道 NTT 单元除了读取输入数据，还要读取相应模数的常量表。

---

# 13. NTT 内部在做什么

NTT 不是一个黑盒大矩阵乘法。

它会把问题拆成很多级。

如果：

[
N=8
]

那么：

[
\log_2 8=3
]

通常需要 3 个主要阶段：

```text
Stage 0
Stage 1
Stage 2
```

每一阶段会反复执行一种小操作，形式大致是：

```text
输入 u
输入 v
NTT 常量 w

输出 1 = u + v×w mod q
输出 2 = u - v×w mod q
```

这个小操作通常叫：

> **butterfly，蝶形运算。**

名字来自其数据流图形状像蝴蝶。

---

## 14. 一个蝶形单元需要什么

一个基础 NTT 蝶形大致需要：

```text
一个模乘：
v × w mod q

一个模加：
u + 结果 mod q

一个模减：
u - 结果 mod q
```

所以硬件 NTT 单元通常围绕以下部件设计：

```text
模乘器
模加器
模减器
twiddle factor 存储
地址生成单元
```

---

# 15. NTT 数据流中的真正难点

从数学上看，NTT 的规则很固定。

从加速器上看，难点往往不是公式，而是数据搬运。

每个 stage 访问的数据间隔不同。

例如长度为 8 的数据：

```text
[x0, x1, x2, x3, x4, x5, x6, x7]
```

某一阶段可能组合：

```text
x0 和 x1
x2 和 x3
x4 和 x5
x6 和 x7
```

另一阶段可能组合：

```text
x0 和 x2
x1 和 x3
x4 和 x6
x5 和 x7
```

再下一阶段可能组合：

```text
x0 和 x4
x1 和 x5
x2 和 x6
x3 和 x7
```

所以需要解决：

* 两个输入是否能在同一周期读取；
* 写回是否发生存储体冲突；
* 数据是否需要重新排列；
* twiddle factor 怎样同步读取；
* 多个 butterfly 单元如何并行。

这也是 NTT 加速器设计中非常核心的部分。

---

# 16. 为什么密文通常长期保持 NTT 形式

假设要连续执行：

```text
乘法
加法
乘法
加法
```

如果每次乘法都这样：

```text
系数形式
→ NTT
→ 逐位置乘法
→ INTT
→ 系数形式
```

就会反复支付 NTT 和 INTT 的成本。

更好的策略是：

```text
编码或加密后
→ 转成 NTT 形式
→ 后续大多数运算一直保持 NTT 形式
→ 只有确实需要时才转回系数形式
```

数据流变成：

```text
NTT 形式
   │
   ├── 加法
   ├── 逐位置乘法
   ├── 再加法
   ├── 再逐位置乘法
   └── ...
```

这样可以减少格式转换。

OpenFHE 的 CKKS 密文通常主要在 `EVALUATION` 格式下参与运算。

---

# 17. 什么操作会要求回到系数形式

不是所有 CKKS 操作都能完全在 NTT 形式下完成。

一些操作的某些步骤需要读取真正的多项式系数，例如：

* 某些 RNS 模数转换；
* rescale 的部分步骤；
* 从多个 tower 重建整数；
* 最终解密和解码；
* 某些密钥切换中的基转换步骤。

因此真实数据流经常是：

```text
NTT 形式
   │
   ▼
INTT
   │
   ▼
系数形式
   │
   ▼
执行某种模数转换
   │
   ▼
NTT
   │
   ▼
重新进入 NTT 形式
```

这意味着 NTT 和 INTT 不只是密文乘法前后的工具。

它们还会出现在：

* key switching；
* rescale；
* bootstrapping；

等复杂操作内部。

---

# 18. NTT 与上一段“CKKS 编码变换”不是同一个东西

这里很容易混淆。

上一段讲过，CKKS 编码中有一个类似 FFT 的打包变换：

```text
slot
→ 打包变换
→ 多项式系数
```

这一段讲的 NTT 是：

```text
多项式系数
→ NTT
→ 便于模乘的表示
```

二者虽然都具有类似 FFT 的计算结构，但用途不同。

## CKKS 编码变换

作用对象是：

```text
用户的实数或复数 slot
```

目标是：

```text
把 slot 打包进一个多项式
```

主要在浮点或高精度数值域中完成。

---

## NTT

作用对象是：

```text
某一个 tower 内的模 q 整数数组
```

目标是：

```text
加速多项式乘法
```

所有运算都在模 (q_i) 的整数系统中完成。

因此：

```text
CKKS 编码变换 ≠ NTT
```

只是两者的数据流结构有相似之处。

---

# 19. 一个完整的小型数据流

假设一个 tower 中有两个多项式：

```text
A coefficient:
[a0, a1, a2, a3]

B coefficient:
[b0, b1, b2, b3]
```

要计算多项式乘法。

第一步：

```text
A_NTT = NTT(A)
```

得到：

```text
[A0, A1, A2, A3]
```

第二步：

```text
B_NTT = NTT(B)
```

得到：

```text
[B0, B1, B2, B3]
```

第三步逐位置相乘：

```text
C0 = A0 × B0 mod q
C1 = A1 × B1 mod q
C2 = A2 × B2 mod q
C3 = A3 × B3 mod q
```

得到：

```text
C_NTT = [C0, C1, C2, C3]
```

第四步：

```text
C = INTT(C_NTT)
```

得到最终多项式的系数形式。

---

# 20. 扩展到整个 DCRTPoly

假设有三个 tower：

```text
q0 tower
q1 tower
q2 tower
```

完整乘法是：

```text
Tower 0:
A0_NTT[i] × B0_NTT[i] mod q0

Tower 1:
A1_NTT[i] × B1_NTT[i] mod q1

Tower 2:
A2_NTT[i] × B2_NTT[i] mod q2
```

逻辑伪代码：

```cpp
for (tower = 0; tower < L; tower++) {
    for (i = 0; i < N; i++) {
        C[tower][i] =
            A[tower][i] * B[tower][i] mod q[tower];
    }
}
```

这段伪代码成立的前提是：

```text
A、B 都已经处于 NTT 形式
```

---

# 21. 从加速器角度看 NTT 的并行性

现在有两个主要并行维度。

## 第一维：tower 并行

```text
q0 tower、q1 tower、q2 tower
```

可以相互独立处理。

---

## 第二维：butterfly 并行

同一个 NTT stage 中，多个蝶形运算通常也能并行。

例如：

```text
Butterfly 0
Butterfly 1
Butterfly 2
Butterfly 3
```

可以同时执行，只要存储系统能提供足够带宽。

因此硬件结构可能是：

```text
多个 tower 通道
    ×
每个通道多个 butterfly 单元
```

但并行度越高：

* 模乘器数量越多；
* SRAM 端口压力越大；
* twiddle 读取带宽越高；
* 数据重排越复杂。

所以 NTT 加速器通常是计算吞吐和存储带宽之间的权衡。

---

# 22. 这一段的完整位置

到目前为止，数据从用户输入走到了这里：

```text
小数 slot
   │
   ▼
CKKS 打包变换
   │
   ▼
乘 scale 并舍入
   │
   ▼
大整数多项式
   │
   ▼
RNS 拆分
   │
   ▼
DCRTPoly 的多个 tower
   │
   ▼
每个 tower 执行 NTT
   │
   ▼
适合高速多项式运算的 EVALUATION 格式
```

---

# 本段必须留下的结论

## 结论一

每个 tower 都有两种主要表示：

```text
COEFFICIENT：系数形式
EVALUATION：NTT 形式
```

它们表达的是同一个多项式。

## 结论二

多项式在 NTT 形式下，可以通过逐位置模乘完成乘法。

```text
多项式乘法
        ↓ NTT
逐位置模乘
```

## 结论三

NTT 作用于每个 tower 内部：

```text
沿 coefficient/index 这一维进行
```

不同 tower 分别使用自己的模数和 NTT 常量。

## 结论四

密文通常尽可能长期保持 NTT 形式，以避免频繁执行 NTT 和 INTT。

## 结论五

CKKS 编码时的打包变换和 NTT 不是同一个操作：

```text
编码变换：slot → 多项式系数
NTT：多项式系数 → 快速乘法表示
```

下一段只解释：

> **CKKS 密钥生成：私钥和公钥分别是什么，以及为什么公钥是两个多项式。**


# 第 5 段：CKKS 密钥生成——私钥和公钥到底是什么

这一段只讲：

```text
KeyGen
  │
  ├── 生成私钥
  └── 生成公钥
```

暂时不讲加密过程本身。

目标是回答三个问题：

1. 私钥是什么；
2. 公钥为什么包含两个多项式；
3. 公钥和私钥之间有什么关系。

---

# 1. 先从普通公钥加密说起

公钥加密中通常有两把钥匙。

## 公钥

公钥可以交给任何人。

别人使用它：

```text
明文
  │
  ▼
公钥加密
  │
  ▼
密文
```

## 私钥

私钥只能由数据拥有者保存。

它用于：

```text
密文
  │
  ▼
私钥解密
  │
  ▼
明文
```

因此：

```text
公钥：可以公开，用来加密
私钥：必须保密，用来解密
```

CKKS 也是这个基本结构。

---

# 2. CKKS 的密钥不是普通整数

在 CKKS 中，数据最终都表示为多项式。

所以密钥也使用多项式。

私钥通常写成：

[
s(X)
]

为了简化，后面写成：

[
s
]

它不是一个普通数字，而是一个长度为 (N) 的多项式：

```text
s = [s0, s1, s2, ..., s(N-1)]
```

每个位置是一个小整数。

例如，一个极小的示意私钥可能是：

```text
s = [0, 1, -1, 0, 1, 0, ...]
```

真实参数中的长度会大得多。

---

# 3. 私钥的系数为什么很小

私钥系数通常不是任意大整数，而是从很小的范围中随机选择。

例如可能出现：

```text
-1
0
1
```

或者其他较小的随机值。

因此可以暂时把私钥理解为：

> 一个随机生成的、小系数多项式。

这样做有两个工程效果：

* 私钥乘法相对容易处理；
* 噪声增长更容易控制。

至于为什么这样仍然安全，这里不展开。

---

# 4. 公钥包含两个多项式

CKKS 公钥通常可以写成：

[
(b,a)
]

其中：

* (a) 是一个随机大多项式；
* (b) 是根据 (a)、私钥 (s) 和一份小噪声计算出来的。

这里第一次出现：

> **噪声，noise**

现在可以把噪声理解成：

> 一个随机的小多项式，用来隐藏私钥关系。

记作：

[
e
]

它也具有较小的系数。

---

# 5. 公钥是怎样生成的

先生成三个多项式。

## 第一个：私钥 (s)

```text
随机生成一个小系数多项式 s
```

## 第二个：随机多项式 (a)

```text
随机生成一个模 Q 的大多项式 a
```

这里的“大”不是指长度更大，而是指它的每个系数可以覆盖整个模数范围：

[
0\sim Q-1
]

## 第三个：小噪声 (e)

```text
随机生成一个小系数多项式 e
```

然后计算：

[
b=-a\cdot s+e
]

所有运算都在模 (Q) 下进行。

于是公钥是：

[
pk=(b,a)
]

私钥是：

[
sk=s
]

---

# 6. 公式中的负号不用害怕

公式是：

[
b=-as+e
]

也可以写成：

[
b+as=e
]

这个形式更加直观。

意思是：

> 如果知道私钥 (s)，那么把公钥的两个部分按照 (b+as) 组合起来，会得到一个很小的噪声 (e)。

所以：

```text
b + a×s = 小噪声
```

这是公钥和私钥之间最核心的关系。

---

# 7. 为什么不知道私钥时很难利用这个关系

公开的信息是：

```text
a
b
```

攻击者知道：

[
b=-as+e
]

但不知道：

```text
s：私钥
e：随机噪声
```

因此它面对的是：

[
b=-as+e
]

其中有两个未知量。

如果没有噪声 (e)，公式会变成：

[
b=-as
]

这会泄露过于直接的代数关系。

加入噪声后，攻击者看到的是一个被轻微扰动的关系。

CKKS 的安全性就建立在：

> 从大量这种带噪声的多项式关系中恢复秘密 (s) 很困难。

这类问题通常称为：

> RLWE 问题。

目前不需要学习 RLWE 的证明。

只需要知道：

```text
随机多项式关系
+
小噪声
=
隐藏私钥
```

---

# 8. 为什么公钥必须有两个部分

假设公钥只有一个多项式 (b)。

那么加密者缺少一个可以自由参与随机化的公开对象。

使用两个多项式：

[
(b,a)
]

可以让加密过程构造出两个密文组件：

[
(c_0,c_1)
]

并且让私钥解密时通过：

[
c_0+c_1s
]

把明文恢复出来。

所以这两个公钥多项式不是随意设计的。

它们是为了让后面的结构成立：

```text
公钥：
(b, a)

密文：
(c0, c1)

解密：
c0 + c1×s
```

下一段讲加密时，这个关系会完整连起来。

---

# 9. 一个极小的数字示意

为了直观理解，先不用多项式，只用普通数字模拟。

假设模数：

[
Q=101
]

私钥：

[
s=3
]

随机选择：

[
a=20
]

小噪声：

[
e=2
]

计算：

[
b=-a s+e
]

代入：

[
b=-20\times3+2=-58
]

因为所有运算模 101，所以：

[
-58\bmod101=43
]

于是：

[
b=43
]

公钥是：

[
(b,a)=(43,20)
]

私钥是：

[
s=3
]

检查公钥关系：

[
b+as
]

代入：

[
43+20\times3=103
]

模 101 后：

[
103\bmod101=2
]

而 2 正是噪声 (e)。

所以：

[
b+as=e
]

成立。

---

# 10. 把数字示意换回多项式

真实 CKKS 中不是：

```text
a = 20
s = 3
e = 2
```

而是：

```text
a = [a0, a1, ..., a(N-1)]
s = [s0, s1, ..., s(N-1)]
e = [e0, e1, ..., e(N-1)]
```

然后执行：

[
b=-a\cdot s+e
]

这里的：

[
a\cdot s
]

是多项式乘法，不是逐位置普通乘法。

因此在实际实现中，它通常会利用 NTT。

---

# 11. 公钥在 OpenFHE 中的底层形状

前面已经知道，一个多项式在 OpenFHE 中通常由 `DCRTPoly` 表示。

所以：

```text
私钥 s
└── 一个 DCRTPoly
```

公钥：

```text
公钥 pk
├── b：一个 DCRTPoly
└── a：一个 DCRTPoly
```

进一步展开：

```text
b
├── q0 tower
├── q1 tower
├── q2 tower
└── ...

a
├── q0 tower
├── q1 tower
├── q2 tower
└── ...
```

所以公钥的数据量大约是私钥的两倍。

---

# 12. 每个 tower 都独立满足密钥关系

总关系是：

[
b=-as+e\pmod Q
]

拆成 RNS tower 后，在每一个小模数下都成立。

例如在 (q_0) 下：

[
b_0=-a_0s_0+e_0\pmod{q_0}
]

在 (q_1) 下：

[
b_1=-a_1s_1+e_1\pmod{q_1}
]

在 (q_2) 下：

[
b_2=-a_2s_2+e_2\pmod{q_2}
]

这里的下标表示对应 tower，不是 slot。

因此硬件可以逐 tower 生成公钥：

```text
Tower 0:
b0 = -a0×s0 + e0 mod q0

Tower 1:
b1 = -a1×s1 + e1 mod q1

Tower 2:
b2 = -a2×s2 + e2 mod q2
```

---

# 13. 密钥一般处于什么格式

生成公钥时需要计算：

[
a\cdot s
]

这是多项式乘法。

因此通常会把相关多项式放在 NTT 形式中。

数据流大致是：

```text
生成私钥 s
    │
    ▼
转换到 NTT 形式
    │
    ▼
生成随机 a
    │
    ▼
使 a 处于 NTT 形式
    │
    ▼
逐位置执行 a×s
    │
    ▼
加上噪声 e
    │
    ▼
得到 b
```

所以在 OpenFHE 的后续计算中，密钥数据通常也会尽量保持适合多项式乘法的形式。

---

# 14. 密钥生成中的随机性来自哪里

密钥生成需要多次随机采样。

```text
私钥 s：随机
随机公钥部分 a：随机
误差 e：随机
```

但三者的随机分布不同。

## 私钥 (s)

从小数值范围采样。

## 噪声 (e)

也从小数值范围采样，但分布可能与私钥不同。

## 随机多项式 (a)

从整个模数范围均匀采样。

例如在模 (q_i) 的 tower 中，每个元素可能均匀落在：

[
0\sim q_i-1
]

所以：

```text
s 和 e：数值较小
a：覆盖完整模数范围
```

---

# 15. 为什么相同参数下每次生成的密钥都不同

即使以下参数完全相同：

```text
N
模数链
scale
安全级别
```

每次执行 `KeyGen()`，得到的：

```text
s
a
e
b
```

通常也会不同。

因为密钥生成使用随机采样。

因此：

```text
相同 CKKS 参数
≠
相同密钥
```

参数决定数据结构和安全强度。

随机数决定这一对具体的密钥。

---

# 16. 在 OpenFHE 中的调用方式

代码通常类似：

```cpp
auto keyPair = cc->KeyGen();
```

得到的 `keyPair` 中包含：

```text
keyPair.secretKey
keyPair.publicKey
```

概念结构是：

```text
KeyPair
├── secretKey
│   └── s
│
└── publicKey
    ├── b
    └── a
```

---

# 17. 私钥和公钥分别由谁持有

典型部署方式：

```text
数据拥有者
├── 保存私钥
├── 保存或发布公钥
└── 使用私钥解密最终结果
```

服务器：

```text
服务器
├── 可以拿到公钥
├── 可以拿到密文
├── 可以执行密文计算
└── 不应拿到私钥
```

所以：

```text
客户端：KeyGen、Encode、Encrypt、Decrypt、Decode
服务器：EvalAdd、EvalMult、Rotate 等
```

这是最常见的职责划分。

---

# 18. 加速器是否需要负责 KeyGen

不一定。

在很多系统中，密钥生成频率很低：

```text
生成一次密钥
→ 使用很多次
```

而密文乘法、旋转和密钥切换可能反复执行。

因此第一版加速器通常优先实现：

```text
NTT / INTT
模乘和模加
密文乘法
key switching
rescale
rotation
```

KeyGen 可以继续由 CPU 完成。

但 KeyGen 中也包含：

* 随机数采样；
* NTT；
* 多项式逐点乘法；
* 模加减。

所以已有完整 CKKS 算术单元后，支持 KeyGen 并不困难。

---

# 19. 目前不要混淆三类“钥匙”

后面还会出现其他密钥，需要提前区分。

## 私钥

```text
用于最终解密
```

## 公钥

```text
用于加密
```

## 计算辅助密钥

例如后面会讲到：

```text
乘法密钥
旋转密钥
```

它们不是用来直接解密的。

它们帮助服务器完成某些密文运算。

现阶段只讨论了前两种：

```text
secret key
public key
```

---

# 20. 这一段的完整数据流

```text
选择 CKKS 参数
        │
        ▼
随机生成小多项式 s
        │
        ├──────────────────► 私钥 sk
        │
        ▼
随机生成大多项式 a
        │
        ▼
随机生成小噪声 e
        │
        ▼
计算 b = -a×s + e mod Q
        │
        ▼
公钥 pk = (b, a)
```

底层数据结构：

```text
SecretKey
└── DCRTPoly s

PublicKey
├── DCRTPoly b
└── DCRTPoly a
```

---

# 本段必须留下的结论

## 结论一

CKKS 私钥是一个随机的小系数多项式：

[
sk=s
]

## 结论二

CKKS 公钥由两个多项式组成：

[
pk=(b,a)
]

## 结论三

三者满足：

[
b=-as+e
]

等价于：

[
b+as=e
]

其中 (e) 是一个随机的小噪声多项式。

## 结论四

公钥可以公开，私钥必须保密。

## 结论五

在 OpenFHE 中：

```text
私钥 ≈ 1 个 DCRTPoly
公钥 ≈ 2 个 DCRTPoly
```

下一段只解释：

> **CKKS 加密过程：明文多项式怎样和公钥结合，变成两个密文多项式 (c_0,c_1)。**


# 第 6 段：CKKS 加密——明文怎样变成两个密文多项式

上一段得到：

```text
私钥：
s

公钥：
(b, a)
```

并且它们满足：

[
b+as=e
]

其中 (e) 是一个很小的随机噪声多项式。

这一段只讲：

```text
编码后的明文 m
        │
        ▼
使用公钥加密
        │
        ▼
密文 (c0, c1)
```

---

# 1. 加密前已经有什么

用户原始输入可能是：

```text
[1.2, 3.4, -0.5, 8.1]
```

经过前面讲过的步骤：

```text
CKKS 打包
→ 乘 scale
→ 舍入
→ RNS 拆分
→ NTT
```

得到一个编码后的明文多项式：

[
m
]

在 OpenFHE 中，它的底层主要是一个 `DCRTPoly`。

因此加密的输入可以暂时看成：

```text
Plaintext
└── DCRTPoly m
```

这里的 (m) 已经不是普通浮点数组，而是 CKKS 的内部多项式表示。

---

# 2. 加密的输出为什么是两个多项式

CKKS 公钥加密后，通常产生：

[
ct=(c_0,c_1)
]

也就是两个多项式。

在 OpenFHE 中，可以想成：

```text
Ciphertext
├── c0：一个 DCRTPoly
└── c1：一个 DCRTPoly
```

为什么不是一个多项式？

因为解密时要使用下面的组合：

[
c_0+c_1s
]

其中 (s) 是私钥。

加密必须特意构造 (c_0) 和 (c_1)，使得：

[
c_0+c_1s
]

最终等于：

[
m+\text{一小部分噪声}
]

这样才能恢复明文。

---

# 3. 加密时还会生成新的随机数

加密并不是直接把明文和公钥相加。

每次加密还要生成三个新的小随机多项式：

[
v,\quad e_0,\quad e_1
]

先分别解释。

---

## (v)：一次性随机多项式

(v) 是每次加密新生成的、小系数随机多项式。

可以暂时把它理解成：

> 本次加密使用的一次性随机掩码。

例如示意：

```text
v = [0, 1, -1, 0, ...]
```

它不是私钥。

它只服务于这一次加密，之后通常不需要保存。

有的资料把它写成：

[
u
]

名字不同，作用相同。

---

## (e_0) 和 (e_1)：新加入的小噪声

加密时还会生成两份小噪声：

[
e_0,\quad e_1
]

它们也是随机的小系数多项式。

它们的作用是进一步随机化密文，避免密文暴露简单、精确的代数关系。

---

# 4. 加密公式

上一段中，公钥是：

[
pk=(b,a)
]

明文是：

[
m
]

加密时计算：

[
c_0=bv+e_0+m
]

[
c_1=av+e_1
]

于是密文为：

[
ct=(c_0,c_1)
]

这就是公钥加密的核心公式。

先不用一次看懂全部，只看结构：

```text
c0
=
公钥第一部分 × 本次随机数
+ 新噪声
+ 明文

c1
=
公钥第二部分 × 本次随机数
+ 新噪声
```

注意：

> 明文 (m) 只直接加进了 (c_0)。

但仅仅看到 (c_0)，仍然无法直接提取 (m)，因为 (c_0) 还混入了：

[
bv+e_0
]

---

# 5. 用数据流图表示

```text
                    公钥 b
                       │
                       ▼
本次随机多项式 v ──► 多项式乘法
                       │
                       ▼
                      bv
                       │
          ┌────────────┼────────────┐
          │            │            │
          ▼            ▼            ▼
       加明文 m      加噪声 e0      模 Q
          │
          └────────────┬────────────┘
                       ▼
                      c0
```

另外一条路径：

```text
                    公钥 a
                       │
                       ▼
本次随机多项式 v ──► 多项式乘法
                       │
                       ▼
                      av
                       │
                       ▼
                    加噪声 e1
                       │
                       ▼
                     模 Q
                       │
                       ▼
                      c1
```

最后：

```text
Ciphertext
├── c0
└── c1
```

---

# 6. 为什么这样构造之后能够解密

虽然这一段不详细讲解密，但必须简单检查一下，否则公式看起来很随意。

解密时计算：

[
c_0+c_1s
]

把加密公式代进去：

[
c_0=bv+e_0+m
]

[
c_1=av+e_1
]

所以：

[
c_0+c_1s
========

bv+e_0+m+(av+e_1)s
]

展开：

# [

bv+e_0+m+avs+e_1s
]

把含 (v) 的部分放在一起：

# [

m+(b+as)v+e_0+e_1s
]

上一段已经知道：

[
b+as=e
]

因此：

[
c_0+c_1s
========

m+ev+e_0+e_1s
]

也就是说：

[
c_0+c_1s
========

m+\text{小噪声}
]

其中总噪声是：

[
ev+e_0+e_1s
]

因为：

* (e) 很小；
* (v) 很小；
* (e_0) 很小；
* (e_1) 很小；
* (s) 也很小；

所以这部分通常仍然比较小。

解码时，明文的有效数值能够从这些小噪声中恢复出来。

---

# 7. 一个普通数字的极简示意

真实 CKKS 使用多项式和大模数。这里先用普通整数演示结构。

假设：

[
Q=101
]

上一段中的密钥：

[
s=3
]

[
a=20
]

[
b=43
]

它们满足：

[
b+as=2\pmod{101}
]

因为：

[
43+20\times3=103
]

模 101 后等于 2。

假设要加密的明文是：

[
m=10
]

本次加密随机选择：

[
v=2
]

以及两份小噪声：

[
e_0=1,\qquad e_1=-1
]

计算 (c_0)：

[
c_0=bv+e_0+m
]

[
=43\times2+1+10
]

[
=97
]

计算 (c_1)：

[
c_1=av+e_1
]

[
=20\times2-1
]

[
=39
]

所以密文是：

[
(c_0,c_1)=(97,39)
]

---

## 检查解密组合

计算：

[
c_0+c_1s
]

[
=97+39\times3
]

[
=214
]

模 101：

[
214\bmod101=12
]

原始明文是：

[
10
]

得到的是：

[
12
]

多出来的 2 就是总噪声。

根据公式：

[
ev+e_0+e_1s
]

代入：

[
2\times2+1+(-1)\times3
]

[
=4+1-3
]

[
=2
]

所以：

[
12=10+2
]

这个小例子说明：

```text
解密得到的不是严格的 m
而是 m + 小噪声
```

真实 CKKS 中，明文先乘了很大的 scale，因此噪声相对于 scale 足够小时，解码后只表现为很小的小数误差。

---

# 8. 为什么同一个明文每次加密结果不同

假设两次都加密：

[
m
]

第一次随机生成：

[
v^{(1)},e_0^{(1)},e_1^{(1)}
]

得到：

[
(c_0^{(1)},c_1^{(1)})
]

第二次随机生成：

[
v^{(2)},e_0^{(2)},e_1^{(2)}
]

得到：

[
(c_0^{(2)},c_1^{(2)})
]

即使：

* 明文相同；
* 公钥相同；
* CKKS 参数相同；

两份密文通常也不同。

也就是：

```text
Encrypt(m) 第一次 → 密文 A
Encrypt(m) 第二次 → 密文 B

密文 A ≠ 密文 B
```

但它们使用私钥解密后，都得到近似相同的明文。

这是加密必须具备的随机性。

否则如果相同明文总是产生相同密文，服务器就能判断两次输入是否相同。

---

# 9. 为什么不能把 (v)、(e_0)、(e_1) 全设为零

假设：

[
v=0,\qquad e_0=0,\qquad e_1=0
]

那么：

[
c_0=m
]

[
c_1=0
]

密文直接暴露明文，完全没有保密性。

再假设只取消噪声：

[
e_0=e_1=0
]

密文变成：

[
c_0=bv+m
]

[
c_1=av
]

这会暴露更加精确的代数关系，也不符合安全设计。

因此：

> 随机数和噪声不是数值计算中的意外误差，而是加密算法主动加入的安全成分。

---

# 10. “噪声”有两种不同含义

这里需要避免一个容易出现的混淆。

## 加密噪声

例如：

[
e,\ e_0,\ e_1
]

它们是加密算法主动随机生成的。

作用是保护安全性。

---

## CKKS 近似误差

例如编码时：

```text
浮点数
→ 乘 scale
→ 舍入成整数
```

产生的误差。

它来自数值近似。

---

二者都会影响最终精度，但来源不同：

```text
安全噪声：
为了加密安全主动加入

近似误差：
为了把小数表示成整数而产生
```

在工程分析中，最终经常会把它们统一视为“误差预算”的一部分。

但概念上不要混淆。

---

# 11. 加密公式中的运算都是多项式运算

加密公式：

[
c_0=bv+e_0+m
]

[
c_1=av+e_1
]

这里的：

[
bv
]

和：

[
av
]

都是多项式乘法。

不是数组中相同下标直接相乘后的普通结果，除非数据已经处在 NTT 形式。

OpenFHE 通常会让：

* (a)；
* (b)；
* (v)；
* (m)；

处于适合计算的格式。

在 NTT 形式下：

[
bv
]

可以逐 tower、逐位置计算。

---

# 12. 展开到一个 tower

假设当前处理模数 (q_i)。

在这个 tower 中：

```text
b_i[index]
a_i[index]
v_i[index]
m_i[index]
e0_i[index]
e1_i[index]
```

如果都已经是 NTT 形式，那么对每个位置 (j)：

[
c_{0,i}[j]
==========

b_i[j]v_i[j]+e_{0,i}[j]+m_i[j]
\pmod{q_i}
]

[
c_{1,i}[j]
==========

a_i[j]v_i[j]+e_{1,i}[j]
\pmod{q_i}
]

也就是说，每个输出位置主要需要：

```text
c0 路径：
1 次模乘
2 次模加

c1 路径：
1 次模乘
1 次模加
```

两个路径可以在一定程度上并行。

---

# 13. 展开到整个 DCRTPoly

假设有：

[
L
]

个 tower，每个 tower 长度为：

[
N
]

那么加密主要处理：

```text
tower = 0 到 L-1
index = 0 到 N-1
```

逻辑伪代码：

```cpp
for (tower = 0; tower < L; tower++) {
    q = moduli[tower];

    for (index = 0; index < N; index++) {
        c0[tower][index] =
            b[tower][index] * v[tower][index]
            + e0[tower][index]
            + m[tower][index]
            mod q;

        c1[tower][index] =
            a[tower][index] * v[tower][index]
            + e1[tower][index]
            mod q;
    }
}
```

这里假设相关输入已经处于 NTT 形式。

---

# 14. 加密过程中 (v) 是怎样生成的

私钥 (s) 是一个小多项式。

(v) 同样先作为小系数多项式生成，例如：

```text
v coefficient format
=
[0, 1, -1, 0, 1, ...]
```

但要和 NTT 形式的公钥相乘，需要先转换：

```text
小系数随机多项式 v
        │
        ▼
分别映射到每个 q_i
        │
        ▼
形成 DCRTPoly
        │
        ▼
每个 tower 执行 NTT
        │
        ▼
v 的 EVALUATION 形式
```

然后才能执行：

```text
b × v
a × v
```

因此，加密内部也会使用 NTT。

---

# 15. 噪声 (e_0,e_1) 也可能需要 NTT

噪声最初通常在系数形式下采样：

```text
e0 coefficients
e1 coefficients
```

如果输出密文要保持 NTT 形式，那么它们也要转换到 NTT 形式：

```text
e0 coefficient
      │
      ▼
     NTT
      │
      ▼
e0 evaluation
```

同理：

```text
e1 coefficient
      │
      ▼
     NTT
      │
      ▼
e1 evaluation
```

因此一次公钥加密的数据流大致包含：

* 随机采样；
* RNS 映射；
* 多次 NTT；
* 逐位置模乘；
* 逐位置模加。

---

# 16. 完整加密数据流

```text
编码后的明文 m
已经是 DCRTPoly
        │
        ├──────────────────────────────┐
        │                              │
        ▼                              │
随机生成小多项式 v                    │
        │                              │
        ▼                              │
转换为 DCRTPoly                        │
        │                              │
        ▼                              │
每个 tower 执行 NTT                    │
        │                              │
        ▼                              │
      v_NTT                            │
        │                              │
        ├───────────────┐              │
        │               │              │
        ▼               ▼              │
      b×v             a×v              │
        │               │              │
        ▼               ▼              │
随机 e0 并 NTT       随机 e1 并 NTT    │
        │               │              │
        ▼               ▼              │
     bv+e0           av+e1             │
        │                              │
        ▼                              │
      加明文 m ◄────────────────────────┘
        │
        ▼
       c0

右侧得到：
       c1
```

最终输出：

```text
Ciphertext
├── c0：DCRTPoly
└── c1：DCRTPoly
```

---

# 17. OpenFHE 中的调用形式

代码通常类似：

```cpp
auto ciphertext =
    cc->Encrypt(keyPair.publicKey, plaintext);
```

输入：

```text
publicKey
├── b
└── a

plaintext
└── m
```

输出：

```text
ciphertext
├── c0
└── c1
```

概念上执行：

[
c_0=bv+e_0+m
]

[
c_1=av+e_1
]

具体源码中可能会出现额外的常量因子、不同符号约定或命名方式，但数据关系不变：

> 公钥的两个多项式分别乘以同一个一次性随机多项式，再加入噪声，明文加入第一条路径。

---

# 18. Ciphertext 不只有两个 DCRTPoly

OpenFHE 的密文对象除了主要数据：

```text
c0
c1
```

还会保存一些元数据，例如：

```text
Ciphertext
├── elements
│   ├── c0
│   └── c1
│
└── metadata
    ├── level
    ├── scale
    ├── noiseScaleDeg
    ├── slots
    ├── keyTag
    └── 其他参数引用
```

这里新出现的：

> `keyTag`

可以暂时理解为密钥身份标签。

它帮助 OpenFHE 判断：

* 这个密文属于哪一组密钥；
* 应该使用哪一组旋转密钥；
* 应该使用哪一组乘法密钥。

它不是密钥本身。

---

# 19. 从加速器角度，加密的主要计算是什么

公钥加密的主要负载包括：

## 随机采样

生成：

[
v,e_0,e_1
]

这要求安全随机数生成器和采样逻辑。

## NTT

将新采样的多项式转换到 NTT 形式。

## 逐位置模乘

执行：

[
bv,\quad av
]

## 逐位置模加

构造：

[
c_0,\quad c_1
]

因此加密可以复用已有的：

```text
NTT 单元
模乘单元
模加减单元
RNS 数据通路
```

额外需要关注：

```text
安全随机数生成
小分布采样
```

---

# 20. 加密是否一定要放进加速器

不一定。

典型系统中：

```text
客户端：
编码和加密一次

服务器：
对密文执行大量运算
```

如果服务器需要处理很多次：

* 密文乘法；
* 密钥切换；
* rotation；
* rescale；

那么这些运算通常比单次加密更值得优先加速。

但是在高吞吐数据接入场景中，例如不断加密传感器数据，加密吞吐也可能重要。

---

# 本段必须留下的结论

## 结论一

公钥加密输入是：

```text
明文 m
公钥 (b, a)
```

输出是：

```text
密文 (c0, c1)
```

## 结论二

简化后的加密公式是：

[
c_0=bv+e_0+m
]

[
c_1=av+e_1
]

其中 (v,e_0,e_1) 都是本次加密新生成的随机小多项式。

## 结论三

解密组合满足：

[
c_0+c_1s
========

m+\text{小噪声}
]

因此持有私钥的人能够恢复近似明文。

## 结论四

相同明文每次加密通常产生不同密文，因为每次都会重新生成随机数。

## 结论五

在 OpenFHE 中，一个新生成的 CKKS 密文通常包含：

```text
2 个 DCRTPoly：
c0 和 c1
```

下一段只解释：

> **CKKS 解密和解码：为什么计算 (c_0+c_1s) 可以恢复明文，以及如何从 DCRTPoly 最终回到小数 slot。**


对，解密和解码讲到这里已经足够。先把 **DCRTPoly 如何最终变回小数 slot** 补完整，然后进入下一章：密文计算。

# 解码终点：DCRTPoly → 小数 slot

解密完成后，我们得到的不是普通小数，而是一个近似的明文多项式：

[
m'=m+\text{小误差}
]

它仍然以 `DCRTPoly` 保存：

```text
DCRTPoly
├── q0 tower
├── q1 tower
├── q2 tower
└── ...
```

接下来依次经过五步。

---

## 第一步：每个 tower 从 NTT 形式变回系数形式

密文计算期间，多项式通常保持在 NTT 形式：

```text
EVALUATION / NTT format
```

但要恢复原来的大整数系数，必须先对每个 tower 执行 INTT：

```text
q0 NTT tower ──INTT──► q0 coefficient tower
q1 NTT tower ──INTT──► q1 coefficient tower
q2 NTT tower ──INTT──► q2 coefficient tower
```

此时，每个 tower 中的元素重新表示多项式系数在该模数下的余数。

例如同一个系数可能是：

```text
模 q0 的余数：12
模 q1 的余数：14
```

---

## 第二步：使用 CRT，把各个 tower 合并成大整数

前面讲过，一个大整数会被拆成多个余数。

现在执行相反操作。

假设：

[
q_0=17,\qquad q_1=19
]

某个系数在两个 tower 中分别是：

[
12,\qquad14
]

CRT 会寻找一个数 (A)，使得：

[
A\bmod17=12
]

并且：

[
A\bmod19=14
]

在总范围：

[
Q=17\times19=323
]

中，这个数是：

[
A=318
]

因此：

```text
Tower 0：12
Tower 1：14
        │
        ▼ CRT 合并
      318 mod 323
```

这个操作会对多项式的每一个系数执行：

```text
DCRTPoly[tower][coefficient]
              │
              ▼
大整数多项式[coefficient]
```

---

## 第三步：把模数表示恢复成有符号整数

刚才恢复出的：

[
318
]

位于：

[
0\sim322
]

但它实际上可能代表负数。

我们把范围分成两半：

```text
0 到 Q/2         解释为正数
Q/2 到 Q-1       解释为负数
```

这里：

[
Q=323
]

而：

[
318>323/2
]

所以计算：

[
318-323=-5
]

因此：

```text
模数表示：318
实际有符号含义：-5
```

这个步骤通常叫作：

> 中心化表示或 centered lifting。

项目上只需理解为：

> 大于一半模数的数，被解释为负数。

于是我们恢复出有符号整数多项式：

```text
[A0, A1, A2, ..., A(N-1)]
```

---

## 第四步：除以当前 scale

编码时，我们曾经执行：

[
\text{浮点系数}\times\Delta
]

其中 (\Delta) 是 scale。

现在执行相反操作：

[
\text{浮点系数}
\approx
\frac{\text{整数系数}}{\Delta}
]

例如：

[
A=1{,}250{,}003
]

当前 scale 为：

[
\Delta=1{,}000{,}000
]

那么恢复出的系数是：

[
\frac{1{,}250{,}003}{1{,}000{,}000}
===================================

1.250003
]

它接近：

[
1.25
]

多出来的：

[
0.000003
]

来自编码舍入、加密噪声和密文计算误差。

严格地说，OpenFHE 使用的是密文当前记录的**有效 scale**。经过乘法和 rescale 后，它不一定等于最初编码时的 scale。

---

## 第五步：执行与编码相反的打包变换

现在恢复的是：

```text
近似浮点多项式系数
[a0, a1, a2, ..., a(N-1)]
```

但用户想要的是：

```text
slot 向量
[x0, x1, x2, ..., x(slots-1)]
```

因此还需要执行与编码相反的变换：

```text
多项式浮点系数
        │
        ▼
CKKS 解包变换
        │
        ▼
复数 slot
```

编码时是：

```text
slot
→ 打包变换
→ 多项式系数
```

解码时是：

```text
多项式系数
→ 反向解包
→ slot
```

如果用户原本输入的是实数：

```cpp
std::vector<double>
```

解码后的 slot 理论上类似：

```text
1.200001 + 0.0000002i
3.399998 - 0.0000001i
-0.500003 + 0.0000003i
8.100002 - 0.0000002i
```

很小的虚部通常只是数值误差。最终主要读取实部：

```text
[1.200001, 3.399998, -0.500003, 8.100002]
```

---

# DCRTPoly 到 slot 的完整路径

```text
解密后的 DCRTPoly
        │
        ▼
每个 tower 执行 INTT
        │
        ▼
各 tower 的系数余数
        │
        ▼
CRT 合并
        │
        ▼
模 Q 的大整数系数
        │
        ▼
中心化
把接近 Q 的数解释为负数
        │
        ▼
有符号整数多项式
        │
        ▼
除以当前 scale
        │
        ▼
近似浮点多项式系数
        │
        ▼
CKKS 解包变换
        │
        ▼
近似复数 slot
        │
        ▼
取有效 slot，实数场景主要读取实部
```

至此，编码、加密、解密和解码这条主线已经闭环。

---

# 下一章：在密文上进行计算

接下来进入真正与加速器密切相关的部分：

```text
第 1 节：密文加法
第 2 节：密文与明文乘法
第 3 节：密文与密文乘法
第 4 节：重线性化
第 5 节：rescale
第 6 节：rotation 和 key switching
```

先从最简单的密文加法开始。

# 第 7 段：密文加法

假设两个 CKKS 密文分别是：

[
ct_A=(a_0,a_1)
]

[
ct_B=(b_0,b_1)
]

它们分别加密了：

[
m_A
]

和：

[
m_B
]

密文加法直接逐组件相加：

[
ct_C=ct_A+ct_B
]

也就是：

[
c_0=a_0+b_0
]

[
c_1=a_1+b_1
]

输出密文：

[
ct_C=(c_0,c_1)
]

---

## 为什么这样能得到明文相加

第一个密文解密时：

[
a_0+a_1s\approx m_A
]

第二个密文解密时：

[
b_0+b_1s\approx m_B
]

结果密文解密时：

[
c_0+c_1s
]

代入：

[
=(a_0+b_0)+(a_1+b_1)s
]

重新分组：

[
=(a_0+a_1s)+(b_0+b_1s)
]

因此：

[
c_0+c_1s\approx m_A+m_B
]

所以密文组件逐个相加，对应明文 slot 逐个相加。

---

## slot 层看到的效果

假设：

```text
ctA 加密：
[1.2, 3.4, -0.5, 8.1]

ctB 加密：
[2.0, 0.6, 4.5, -1.1]
```

执行：

```cpp
auto ctC = cc->EvalAdd(ctA, ctB);
```

解密后近似得到：

```text
[3.2, 4.0, 4.0, 7.0]
```

每个 slot 独立相加：

```text
slot 0：1.2  + 2.0  = 3.2
slot 1：3.4  + 0.6  = 4.0
slot 2：-0.5 + 4.5  = 4.0
slot 3：8.1  - 1.1  = 7.0
```

---

## DCRTPoly 层如何计算

每个密文组件都是一个 DCRTPoly：

```text
ctA
├── a0：DCRTPoly
└── a1：DCRTPoly

ctB
├── b0：DCRTPoly
└── b1：DCRTPoly
```

计算结果：

```text
ctC
├── c0 = a0 + b0
└── c1 = a1 + b1
```

继续展开到 tower 和数组位置：

```cpp
for (tower = 0; tower < L; tower++) {
    q = moduli[tower];

    for (index = 0; index < N; index++) {
        c0[tower][index] =
            (a0[tower][index] + b0[tower][index]) mod q;

        c1[tower][index] =
            (a1[tower][index] + b1[tower][index]) mod q;
    }
}
```

它只需要模加法，不需要多项式乘法。

---

## NTT 形式下能直接加吗

可以。

如果两个输入都处于 NTT 形式：

```text
a0、a1：NTT 形式
b0、b1：NTT 形式
```

那么直接逐位置模加即可。

不需要：

```text
INTT
→ 加法
→ NTT
```

因此密文加法非常便宜。

---

## 加法前必须兼容

虽然公式简单，但两个密文不能完全随意相加。

它们至少需要在以下方面兼容。

### 相同的密钥

两个密文通常应当属于同一把私钥。

否则：

```text
ctA 使用私钥 sA
ctB 使用私钥 sB
```

无法用一个私钥解密相加结果。

### 相同的 tower 集合

例如不能直接把：

```text
ctA：q0, q1, q2, q3
```

和：

```text
ctB：q0, q1, q2
```

当成完全相同形状的数组相加。

OpenFHE 可能先把较高层的密文调整到较低层，使双方都只保留：

```text
q0, q1, q2
```

### scale 应当接近

假设一个密文中的整数近似表示：

[
m_A\times10^6
]

另一个表示：

[
m_B\times10^{12}
]

直接把整数相加没有正确含义，因为它们使用了不同的“单位”。

类似于直接计算：

```text
1 米 + 1 毫米
```

必须先统一单位。

OpenFHE 的自动 scale 管理可能会进行调整，但从算法上看，密文加法要求双方使用兼容的 scale。

---

## 密文加法会发生什么变化

执行加法后：

```text
密文组件数量：
2 → 2

tower 数量：
通常不变

scale：
通常保持不变

level：
通常保持不变
```

噪声会相加，但不会像密文乘法那样快速增长。

---

## 从加速器角度看

密文加法本质上是：

```text
读取两个输入
→ 模加
→ 写出结果
```

每个输出元素只进行一次简单的模加。

因此它经常不是计算受限，而是：

> **内存带宽受限。**

对于两个组件、(L) 个 tower、每个 tower 长度为 (N)，大约需要处理：

[
2LN
]

个元素。

加速器数据通路：

```text
内存读取 a0、b0
        │
        ▼
     模加单元
        │
        ▼
      写出 c0

内存读取 a1、b1
        │
        ▼
     模加单元
        │
        ▼
      写出 c1
```

后续更复杂的操作，也会大量复用这个模加单元。


# 第 8 段：密文与明文相乘

这一段讲：

```text
一个加密向量
×
一个未加密向量或常数
```

在 OpenFHE 中通常对应：

```cpp
auto ctOut = cc->EvalMult(ct, plaintext);
```

或者直接乘一个普通常数：

```cpp
auto ctOut = cc->EvalMult(ct, 2.0);
```

暂时不讲两个密文相乘。

---

# 1. 先看 slot 层的效果

假设密文 `ct` 加密了：

```text
[1.2, 3.4, -0.5, 8.1]
```

明文 `pt` 编码了：

```text
[2.0, 1.0, 4.0, 0.5]
```

执行：

```cpp
auto ctOut = cc->EvalMult(ct, pt);
```

解密后近似得到：

```text
[2.4, 3.4, -2.0, 4.05]
```

也就是逐 slot 相乘：

```text
slot 0：1.2  × 2.0 = 2.4
slot 1：3.4  × 1.0 = 3.4
slot 2：-0.5 × 4.0 = -2.0
slot 3：8.1  × 0.5 = 4.05
```

虽然底层执行的是多项式运算，但 CKKS 编码保证其逻辑效果是 slot-wise multiplication。

---

# 2. 明文在这里不是普通数组

调用乘法前，明文向量也已经经过 CKKS 编码：

```text
普通向量
[2.0, 1.0, 4.0, 0.5]
        │
        ▼
CKKS 编码
        │
        ▼
明文多项式 p
```

所以底层真正执行的是：

```text
密文多项式
×
明文多项式
```

而不是直接让硬件读取 `double` 数组。

---

# 3. 密文有两个组件

设输入密文为：

[
ct=(c_0,c_1)
]

它解密时满足：

[
c_0+c_1s\approx m
]

这里：

* (m) 是被加密的明文；
* (s) 是私钥。

现在要乘明文 (p)。

输出密文定义为：

[
ct'=(c_0p,\ c_1p)
]

也就是：

[
c'_0=c_0p
]

[
c'_1=c_1p
]

---

# 4. 为什么这样能够得到明文乘法

输出密文解密时计算：

[
c'_0+c'_1s
]

代入：

[
=c_0p+c_1ps
]

提取 (p)：

[
=(c_0+c_1s)p
]

而原密文满足：

[
c_0+c_1s\approx m
]

所以：

[
c'_0+c'_1s\approx mp
]

因此密文的两个组件都乘同一个明文多项式，就能让加密内容乘上这个明文。

---

# 5. 密文组件数量不会增加

输入：

```text
Ciphertext
├── c0
└── c1
```

乘明文之后：

```text
Ciphertext
├── c0 × p
└── c1 × p
```

仍然只有两个组件。

也就是：

```text
组件数量：
2 → 2
```

这点和后面的“密文乘密文”很不一样。

两个密文相乘后，组件数量会先从 2 变成 3。

---

# 6. DCRTPoly 层如何计算

输入密文：

```text
ct
├── c0：DCRTPoly
└── c1：DCRTPoly
```

明文：

```text
pt
└── p：DCRTPoly
```

输出：

```text
ctOut
├── d0 = c0 × p
└── d1 = c1 × p
```

展开到 tower：

```text
Tower 0:
d0_0 = c0_0 × p_0 mod q0
d1_0 = c1_0 × p_0 mod q0

Tower 1:
d0_1 = c0_1 × p_1 mod q1
d1_1 = c1_1 × p_1 mod q1

...
```

---

# 7. 在 NTT 形式下，乘法是逐位置模乘

假设所有多项式都已经处于 NTT 形式。

那么对于每个 tower (i) 和数组位置 (j)：

[
d_{0,i}[j]
==========

c_{0,i}[j]\cdot p_i[j]\pmod{q_i}
]

[
d_{1,i}[j]
==========

c_{1,i}[j]\cdot p_i[j]\pmod{q_i}
]

伪代码：

```cpp
for (tower = 0; tower < L; tower++) {
    q = moduli[tower];

    for (index = 0; index < N; index++) {
        d0[tower][index] =
            c0[tower][index] * p[tower][index] mod q;

        d1[tower][index] =
            c1[tower][index] * p[tower][index] mod q;
    }
}
```

所以真正的主计算是：

```text
2 × L × N
```

次逐位置模乘。

---

# 8. 为什么不需要再做一次多项式卷积

如果数据处于系数形式，多项式乘法本来需要大量交叉计算。

但现在：

```text
c0、c1、p
```

都处于 NTT 形式。

所以：

```text
多项式乘法
```

直接变成：

```text
NTT 数组逐位置乘法
```

不需要先执行 INTT。

也不需要在乘完后立即执行 INTT。

输出仍然可以保持在 NTT 形式，继续参加后续密文运算。

---

# 9. 乘一个普通常数有什么不同

假设只需要：

[
2m
]

代码可能写成：

```cpp
auto ctOut = cc->EvalMult(ct, 2.0);
```

逻辑效果是：

```text
[1.2, 3.4, -0.5, 8.1]
× 2
=
[2.4, 6.8, -1.0, 16.2]
```

从概念上看，OpenFHE 会把常数 2 编码成所有有效 slot 都为 2 的明文：

```text
[2, 2, 2, 2, ...]
```

然后执行密文与明文乘法。

底层仍然相当于：

```text
c0 × 编码后的常数多项式
c1 × 编码后的常数多项式
```

实际实现可能对常数乘法使用更专门的路径，但数学效果相同。

---

# 10. 这里第一次必须认真看 scale

假设密文中的值使用 scale：

[
\Delta_c
]

也就是密文内部大致保存：

[
m\Delta_c
]

明文 (p) 使用 scale：

[
\Delta_p
]

内部大致保存：

[
p\Delta_p
]

二者相乘后：

[
(m\Delta_c)(p\Delta_p)
======================

mp(\Delta_c\Delta_p)
]

因此输出的新 scale 是：

[
\Delta_{\text{out}}
===================

\Delta_c\Delta_p
]

---

## 一个简单例子

假设：

[
\Delta_c=1000
]

密文中的 1.2 大致表示为：

[
1.2\times1000=1200
]

明文中的 2.0 也使用：

[
\Delta_p=1000
]

表示为：

[
2.0\times1000=2000
]

相乘：

[
1200\times2000=2{,}400{,}000
]

真正结果是：

[
1.2\times2.0=2.4
]

而：

[
2.4\times1{,}000{,}000
======================

2{,}400{,}000
]

所以相乘后的 scale 变成：

[
1000\times1000=1{,}000{,}000
]

也就是：

```text
乘法前：
scale ≈ Δ

乘法后：
scale ≈ Δ²
```

---

# 11. scale 变大为什么是问题

连续乘法时：

```text
初始 scale：Δ

一次乘法后：Δ²

再乘一次：Δ³
```

内部整数会迅速变大。

但 CKKS 底层能容纳的整数范围只有：

[
0\sim Q-1
]

如果有效数值持续增长，最终会接近或超过模数范围，数据就无法正确解释。

因此，乘法之后通常需要进行一个操作：

> **rescale，重新缩放。**

它的直观作用是：

```text
把过大的 scale 降回正常范围
```

例如：

```text
Δ²
  │
  ▼ rescale
约回到 Δ
```

rescale 会在后面的独立章节详细讲。

这里先记住：

> 乘法会使 scale 相乘，因此乘法之后往往需要 rescale。

---

# 12. 密文乘明文也会消耗乘法层级吗

通常会。

虽然它比密文乘密文简单，但只要明文也以较大的 scale 编码，结果 scale 就会增长。

随后执行 rescale 时，通常会丢掉一个 tower。

因此：

```text
密文 × 编码明文
```

一般也可能消耗一层模数资源。

但是某些特殊常数乘法可能采用不同的缩放策略，具体是否消耗一层取决于：

* 常数怎样编码；
* OpenFHE 使用的 scaling technique；
* 是否执行 rescale；
* 计算图后面需要怎样对齐 scale。

现阶段先采用最常见的理解：

```text
普通 CKKS 乘法
→ scale 增大
→ 通常需要 rescale
→ 通常消耗一个 tower
```

---

# 13. 加法和乘明文的区别

## 密文加法

```text
组件：
2 → 2

主要运算：
模加

scale：
通常不变

tower：
通常不变
```

## 密文乘明文

```text
组件：
2 → 2

主要运算：
模乘

scale：
通常相乘并变大

tower：
乘法本身通常不立即减少；
后续 rescale 可能减少
```

---

# 14. 从加速器角度看

密文与明文乘法的数据流非常规整：

```text
读取 c0 和 p
      │
      ▼
逐位置模乘
      │
      ▼
写出 d0

读取 c1 和 p
      │
      ▼
逐位置模乘
      │
      ▼
写出 d1
```

明文 (p) 会被两个密文组件重复使用：

```text
p 同时用于：
c0 × p
c1 × p
```

因此硬件可以考虑让明文数据只从外部内存读取一次，然后在片上复用：

```text
                    ┌──► c0 × p ──► d0
读取 p 到片上缓存 ─┤
                    └──► c1 × p ──► d1
```

这样能减少明文读取流量。

---

# 15. 它通常是计算密集还是带宽密集

每读取一对输入元素，只执行一次模乘。

相比 NTT、key switching 等复杂操作，它的计算复用不高。

因此性能可能同时受限于：

* 模乘器吞吐；
* 外部内存带宽；
* 片上缓存能否复用明文；
* 密文和明文的数据布局。

如果模乘器很多，但每周期无法提供足够的：

```text
c0、c1、p
```

数据，计算单元仍然会空闲。

---

# 本段必须留下的结论

## 结论一

密文乘明文的公式是：

[
(c_0,c_1)\times p
=================

(c_0p,c_1p)
]

## 结论二

密文组件数量不变：

```text
2 → 2
```

## 结论三

在 NTT 形式下，两个多项式乘法都变成逐位置模乘。

## 结论四

slot 层的效果是：

```text
密文向量
×
明文向量
=
逐 slot 相乘
```

## 结论五

乘法后 scale 会相乘：

[
\Delta_{\text{out}}
===================

\Delta_c\Delta_p
]

因此后续通常需要 rescale。

下一段进入 CKKS 的第一个真正复杂操作：

> **密文与密文相乘：为什么两个二组件密文相乘后，会先产生三个组件。**



# 第 9 段：密文与密文相乘——为什么会从两个组件变成三个

前面讲过，一个刚加密得到的 CKKS 密文通常有两个组件：

[
ct=(c_0,c_1)
]

解密时计算：

[
c_0+c_1s
]

其中 (s) 是私钥。

现在考虑两个密文：

[
ct_A=(a_0,a_1)
]

[
ct_B=(b_0,b_1)
]

它们分别加密：

[
m_A,\qquad m_B
]

我们希望服务器直接计算：

[
m_A\times m_B
]

---

# 1. 先看 slot 层的效果

假设第一个密文加密：

```text
ctA：
[1.2, 3.4, -0.5, 8.1]
```

第二个密文加密：

```text
ctB：
[2.0, 1.0, 4.0, 0.5]
```

执行：

```cpp
auto ctOut = cc->EvalMult(ctA, ctB);
```

最终解密后，希望近似得到：

```text
[2.4, 3.4, -2.0, 4.05]
```

即逐 slot 相乘：

```text
slot 0：1.2  × 2.0 = 2.4
slot 1：3.4  × 1.0 = 3.4
slot 2：-0.5 × 4.0 = -2.0
slot 3：8.1  × 0.5 = 4.05
```

底层并不知道这些 slot 的具体含义。

它只负责执行密文多项式运算。

---

# 2. 先把两个密文的解密表达式写出来

第一个密文解密时：

[
a_0+a_1s\approx m_A
]

第二个密文解密时：

[
b_0+b_1s\approx m_B
]

如果要得到明文乘积，就应该让结果密文在解密时近似等于：

[
m_A m_B
]

因此可以直接把两个解密表达式相乘：

[
(a_0+a_1s)(b_0+b_1s)
]

---

# 3. 展开这个乘法

使用普通的括号展开：

[
(a_0+a_1s)(b_0+b_1s)
]

得到：

[
a_0b_0+a_0b_1s+a_1b_0s+a_1b_1s^2
]

把相同的私钥次数放在一起：

[
a_0b_0
+
(a_0b_1+a_1b_0)s
+
a_1b_1s^2
]

现在定义三个新组件：

[
d_0=a_0b_0
]

[
d_1=a_0b_1+a_1b_0
]

[
d_2=a_1b_1
]

于是：

[
(a_0+a_1s)(b_0+b_1s)
====================

d_0+d_1s+d_2s^2
]

所以原始乘法结果是：

[
ct_{\text{raw}}=(d_0,d_1,d_2)
]

---

# 4. 为什么会出现第三个组件

乘法前，每个密文的解密表达式只有：

[
\text{常数部分}+\text{一次私钥部分}
]

也就是：

[
c_0+c_1s
]

两个这样的表达式相乘，会自然出现：

[
s\times s=s^2
]

所以需要一个新的组件 (d_2)，保存乘在 (s^2) 前面的多项式。

可以类比普通代数：

[
(x+1)(x+2)=x^2+3x+2
]

两个一次式相乘，会产生二次项。

CKKS 中也是一样：

```text
两个“关于私钥 s 的一次式”
            │
            ▼
          相乘
            │
            ▼
出现关于 s 的二次项 s²
```

因此组件数量从：

```text
2 → 3
```

---

# 5. 输出的三个组件分别是什么

输入：

```text
ctA
├── a0
└── a1

ctB
├── b0
└── b1
```

输出：

```text
ctRaw
├── d0 = a0 × b0
├── d1 = a0 × b1 + a1 × b0
└── d2 = a1 × b1
```

数据流可以画成：

```text
a0 ─────×──── b0 ─────────────► d0

a0 ─────×──── b1 ──┐
                    ├── 加法 ──► d1
a1 ─────×──── b0 ──┘

a1 ─────×──── b1 ─────────────► d2
```

这里的每个乘号都是：

> 多项式乘法。

---

# 6. 一次密文乘法需要多少次多项式乘法

按照上面的公式：

[
d_0=a_0b_0
]

需要 1 次。

[
d_1=a_0b_1+a_1b_0
]

需要 2 次乘法和 1 次加法。

[
d_2=a_1b_1
]

需要 1 次乘法。

总计：

```text
4 次多项式乘法
1 次多项式加法
```

不过因为密文通常已经处于 NTT 形式，所以这里的多项式乘法实际上是逐位置模乘。

---

# 7. 展开到某一个 tower

假设现在处理第 (i) 个 tower，模数为：

[
q_i
]

对于某一个 NTT 位置 (j)，输入数据是：

```text
a0[i][j]
a1[i][j]
b0[i][j]
b1[i][j]
```

输出：

[
d_0[i][j]
=========

a_0[i][j]b_0[i][j]
\pmod{q_i}
]

[
d_1[i][j]
=========

a_0[i][j]b_1[i][j]
+
a_1[i][j]b_0[i][j]
\pmod{q_i}
]

[
d_2[i][j]
=========

a_1[i][j]b_1[i][j]
\pmod{q_i}
]

伪代码：

```cpp
for (tower = 0; tower < L; tower++) {
    q = moduli[tower];

    for (index = 0; index < N; index++) {
        d0[tower][index] =
            a0[tower][index] *
            b0[tower][index] mod q;

        d1[tower][index] =
            a0[tower][index] *
            b1[tower][index]
            +
            a1[tower][index] *
            b0[tower][index]
            mod q;

        d2[tower][index] =
            a1[tower][index] *
            b1[tower][index] mod q;
    }
}
```

---

# 8. 为什么这里不需要立即执行 NTT

输入密文通常已经处于：

```text
EVALUATION / NTT 形式
```

因此：

```text
a0 × b0
a0 × b1
a1 × b0
a1 × b1
```

都可以直接使用逐位置模乘完成。

原始乘法过程大致是：

```text
读取 a0、a1、b0、b1
          │
          ▼
执行四组逐位置模乘
          │
          ▼
计算中间和
          │
          ▼
输出 d0、d1、d2
```

输出也继续保持 NTT 形式。

---

# 9. 硬件上不一定要真的存四个乘法结果

直接理解时，可以写成四个中间结果：

```text
t00 = a0 × b0
t01 = a0 × b1
t10 = a1 × b0
t11 = a1 × b1
```

然后：

```text
d0 = t00
d1 = t01 + t10
d2 = t11
```

但硬件不一定要把：

```text
t00、t01、t10、t11
```

全部写回内存。

可以在计算单元内部直接累加：

```text
读取 a0、a1、b0、b1
        │
        ├── a0×b0 ──────────► d0
        │
        ├── a0×b1 ──┐
        │             ├──────► d1
        ├── a1×b0 ──┘
        │
        └── a1×b1 ──────────► d2
```

这样可以减少中间数据流量。

---

# 10. 结果为什么仍然能够正确解密

原始结果密文是：

[
(d_0,d_1,d_2)
]

它不能再用原来的二组件解密公式：

[
d_0+d_1s
]

而要使用：

[
d_0+d_1s+d_2s^2
]

代入三个组件：

[
a_0b_0
+
(a_0b_1+a_1b_0)s
+
a_1b_1s^2
]

重新组合：

[
(a_0+a_1s)(b_0+b_1s)
]

而：

[
a_0+a_1s\approx m_A
]

[
b_0+b_1s\approx m_B
]

因此：

[
d_0+d_1s+d_2s^2
\approx
m_A m_B
]

所以三组件密文确实加密了明文乘积。

---

# 11. 乘法后 scale 会发生什么

假设两个输入密文的 scale 都是：

[
\Delta
]

第一个密文内部近似表示：

[
m_A\Delta
]

第二个密文内部近似表示：

[
m_B\Delta
]

相乘后：

[
(m_A\Delta)(m_B\Delta)
======================

m_Am_B\Delta^2
]

所以输出 scale 变成：

[
\Delta_{\text{out}}=\Delta^2
]

例如：

```text
乘法前：
scale A = 2^40
scale B = 2^40

乘法后：
scale = 2^80
```

因此密文乘法之后，通常还需要：

```text
rescale
```

把 scale 从大约：

[
\Delta^2
]

降回大约：

[
\Delta
]

rescale 之后才方便继续下一轮乘法和加法。

---

# 12. 乘法后的误差也会增大

假设两个密文解密结果分别是：

[
m_A+\epsilon_A
]

[
m_B+\epsilon_B
]

其中：

[
\epsilon_A,\epsilon_B
]

是小误差。

相乘后：

[
(m_A+\epsilon_A)(m_B+\epsilon_B)
]

展开：

[
m_Am_B
+
m_A\epsilon_B
+
m_B\epsilon_A
+
\epsilon_A\epsilon_B
]

因此乘法会让已有误差互相作用。

通常来说：

```text
加法：
误差相加

乘法：
数据和误差互相相乘
```

所以乘法比加法更容易消耗精度。

这也是 CKKS 连续乘法次数有限的原因之一。

---

# 13. 为什么不能一直保留三个组件

从正确性看，三组件密文可以解密。

但如果继续与一个二组件密文相乘：

[
(d_0+d_1s+d_2s^2)(b_0+b_1s)
]

会产生：

[
s^3
]

于是组件数量会从：

```text
3 → 4
```

再乘一次可能变成：

```text
4 → 5
```

如果一直这样计算：

* 密文越来越大；
* 内存流量越来越高；
* 后续乘法次数越来越多；
* 解密需要计算更高次的 (s)；
* 算法复杂度持续增长。

所以 CKKS 通常不会长期保留三组件结果。

它会执行一个操作，把：

```text
(d0, d1, d2)
```

重新变成近似等价的：

```text
(c0', c1')
```

这个操作叫：

> **relinearization，重线性化。**

---

# 14. 重线性化直观上做什么

三组件密文的解密式是：

[
d_0+d_1s+d_2s^2
]

目标是将其转换成：

[
c'_0+c'_1s
]

两者应当加密相同的结果：

[
c'_0+c'_1s
\approx
d_0+d_1s+d_2s^2
]

所以重线性化的核心任务是：

> 把 (d_2s^2) 的影响重新装进两个普通组件中。

服务器不知道私钥 (s)，因此它不能直接计算：

[
d_2s^2
]

这时就需要一把专门的辅助密钥：

> **乘法评估密钥，multiplication evaluation key。**

它帮助服务器在不知道私钥的情况下，处理 (s^2) 项。

---

# 15. OpenFHE 的高层 `EvalMult` 通常不是只做原始乘法

概念上，密文乘密文可拆成：

```text
第一步：原始乘法
2 个组件 × 2 个组件
        │
        ▼
3 个组件

第二步：重线性化
3 个组件
        │
        ▼
2 个组件

第三步：根据缩放策略进行 rescale
scale 过大
        │
        ▼
scale 降低、tower 减少
```

所以用户调用：

```cpp
cc->EvalMult(ctA, ctB);
```

时，通常期望得到适合继续计算的二组件密文，而不是把三组件原始结果直接交给用户。

在理解加速器数据流时，最好把这几个阶段分开：

```text
Raw Multiply
→ Relinearization
→ Rescale
```

---

# 16. 特殊情况：密文平方

如果两个输入密文完全相同：

[
ct_A=ct_B=(c_0,c_1)
]

那么平方是：

[
(c_0+c_1s)^2
]

展开：

[
c_0^2+2c_0c_1s+c_1^2s^2
]

所以：

[
d_0=c_0^2
]

[
d_1=2c_0c_1
]

[
d_2=c_1^2
]

普通两个不同密文相乘需要 4 次多项式乘法：

```text
a0b0
a0b1
a1b0
a1b1
```

平方只需要 3 次：

```text
c0²
c0c1
c1²
```

然后把中间项乘 2。

所以专门的平方路径可以节省一次多项式乘法。

---

# 17. 从加速器角度看原始密文乘法

对于每个 tower 和每个 NTT 位置，需要读取：

```text
a0
a1
b0
b1
```

并产生：

```text
d0
d1
d2
```

核心算术是：

```text
4 次模乘
1 次模加
```

如果模乘器数量足够，可以并行计算四个乘积。

如果硬件资源有限，也可以复用一个或两个模乘器，分多个周期完成。

---

## 方案一：四个模乘器

```text
a0×b0 ──► d0

a0×b1 ──┐
         ├──► d1
a1×b0 ──┘

a1×b1 ──► d2
```

优点：

```text
吞吐高
```

缺点：

```text
模乘器面积大
输入带宽要求高
```

---

## 方案二：两个模乘器

可以分两轮计算：

```text
第 1 轮：
a0×b0
a0×b1

第 2 轮：
a1×b0
a1×b1
```

需要保存部分中间结果，但硬件面积较小。

---

# 18. 原始乘法本身不是全部成本

单看原始乘法，它只是规则的逐点模乘和模加。

真正昂贵的部分通常还包括后面的：

```text
重线性化
```

因为重线性化需要：

* 分解 (d_2)；
* 在不同模数集合之间转换；
* 读取体积很大的评估密钥；
* 执行大量乘加；
* 再转换回正常模数集合。

因此在完整的密文乘法中：

> 原始 2×2 乘法通常不是唯一瓶颈，重线性化经常占据更大的计算量和内存流量。

---

# 19. 本段完整数据流

```text
密文 A
├── a0
└── a1

密文 B
├── b0
└── b1
        │
        ▼
原始密文乘法
        │
        ├── d0 = a0b0
        ├── d1 = a0b1 + a1b0
        └── d2 = a1b1
        │
        ▼
三组件密文
(d0, d1, d2)
        │
        ▼
重线性化
        │
        ▼
二组件密文
(c0', c1')
        │
        ▼
rescale
        │
        ▼
适合继续计算的结果密文
```

---

# 本段必须留下的结论

## 结论一

两个二组件密文相乘，原始结果有三个组件：

[
(d_0,d_1,d_2)
]

## 结论二

三个组件分别为：

[
d_0=a_0b_0
]

[
d_1=a_0b_1+a_1b_0
]

[
d_2=a_1b_1
]

## 结论三

第三个组件出现是因为：

[
s\times s=s^2
]

## 结论四

原始乘法结果使用：

[
d_0+d_1s+d_2s^2
]

进行解密。

## 结论五

密文乘法后通常还需要两个处理：

```text
重线性化：3 个组件 → 2 个组件
rescale：降低过大的 scale
```

下一段只讲：

> **重线性化为什么需要乘法评估密钥，以及如何把 (d_2s^2) 重新变成只包含 (1) 和 (s) 的形式。**



# 第 10 段：重线性化——怎样把三个密文组件重新压回两个

上一段中，两个密文相乘后得到：

[
ct_{\text{raw}}=(d_0,d_1,d_2)
]

它的解密表达式是：

[
d_0+d_1s+d_2s^2
]

这里出现了私钥的平方：

[
s^2
]

重线性化要解决的问题是：

```text
输入：
d0 + d1·s + d2·s²

输出：
c0' + c1'·s

要求：
两者代表相同的明文结果
```

也就是把：

```text
3 个密文组件
```

重新变成：

```text
2 个密文组件
```

这一段暂时不讲 rescale。

---

## 1. 为什么不能直接丢掉 (d_2)

可能最先想到：

```text
(d0, d1, d2)
     ↓
直接删除 d2
     ↓
(d0, d1)
```

但这样解密结果会从：

[
d_0+d_1s+d_2s^2
]

变成：

[
d_0+d_1s
]

缺少：

[
d_2s^2
]

这一整部分。

所以 (d_2) 不能丢掉。

真正需要做的是：

> 把 (d_2s^2) 的作用转移到两个新组件中。

---

# 2. 服务器为什么不能自己计算 (d_2s^2)

服务器知道：

```text
d2
```

但它不知道：

```text
私钥 s
```

因此它无法直接计算：

[
d_2s^2
]

如果服务器知道 (s)，它就能直接解密所有密文，系统也就失去意义了。

所以需要一种特殊辅助数据，让服务器能够完成：

```text
与 s² 有关的转换
```

但不能获得私钥本身。

这个辅助数据叫：

> **乘法评估密钥，multiplication evaluation key。**

也经常叫：

> **重线性化密钥，relinearization key。**

在 OpenFHE 代码和文档中，也可能统称为：

> **evaluation key，评估密钥。**

---

# 3. 乘法评估密钥的核心作用

乘法评估密钥提供了一种能力：

```text
把“使用 s² 解密的数据”
        │
        ▼
转换成“使用 s 解密的数据”
```

所以也可以把重线性化理解成：

> 从私钥 (s^2) 切换回私钥 (s)。

注意，(s^2) 并不是真的另一位用户的私钥。

它只是三组件密文解密表达式中出现的私钥二次项。

这个过程属于：

> **key switching，密钥切换。**

重线性化是密钥切换的一种具体用途。

---

# 4. 最理想的辅助密钥长什么样

先做一个过度简化的设想。

假设评估密钥包含两个多项式：

[
(k_0,k_1)
]

并且满足：

[
k_0+k_1s\approx s^2
]

这意味着：

```text
(k0, k1)
```

可以被看作一个“加密了 (s^2)”的二组件密文。

现在把它乘上 (d_2)：

[
(d_2k_0,\ d_2k_1)
]

使用私钥 (s) 解密：

[
d_2k_0+d_2k_1s
]

提取 (d_2)：

[
=d_2(k_0+k_1s)
]

因为：

[
k_0+k_1s\approx s^2
]

所以：

[
d_2k_0+d_2k_1s\approx d_2s^2
]

于是可以定义：

[
c'_0=d_0+d_2k_0
]

[
c'_1=d_1+d_2k_1
]

解密时：

[
c'_0+c'_1s
]

等于：

[
d_0+d_1s+d_2(k_0+k_1s)
]

近似得到：

[
d_0+d_1s+d_2s^2
]

这样就成功把三组件密文转换成二组件密文。

---

# 5. 为什么真实算法不能只使用一对 ((k_0,k_1))

刚才的简化方法中，需要计算：

[
d_2k_0
]

和：

[
d_2k_1
]

但 (d_2) 是一个范围非常大的多项式。

如果直接这样设计：

* 评估密钥中的数值范围很大；
* 噪声会难以控制；
* 中间乘法容易溢出有效模数范围；
* 运算精度和安全性都不好管理。

因此实际算法不会把整个 (d_2) 一次性处理。

它会先把 (d_2) 拆成若干较小的部分。

---

# 6. 什么叫“分解 (d_2)”

先用普通十进制整数理解。

假设：

[
d_2=437
]

可以拆成：

[
437=7\times1+3\times10+4\times100
]

也就是：

```text
个位部分：7
十位部分：3
百位部分：4
```

写成：

[
d_2=d_{2,0}G_0+d_{2,1}G_1+d_{2,2}G_2
]

其中：

[
G_0=1,\qquad G_1=10,\qquad G_2=100
]

而：

[
d_{2,0}=7,\qquad d_{2,1}=3,\qquad d_{2,2}=4
]

这里的 (G_j) 可以理解成每个部分的权重。

真实 CKKS 不会使用十进制拆分，但核心思想相同：

> 把一个大对象拆成多个较小部分，再分别处理。

---

# 7. 评估密钥也要对应这些分解部分

假设：

[
d_2=\sum_j d_{2,j}G_j
]

评估密钥会包含多对多项式：

[
(k_{0,j},k_{1,j})
]

每一对满足：

[
k_{0,j}+k_{1,j}s
\approx
G_js^2
]

注意右侧多了权重：

[
G_j
]

因此：

```text
第 0 对评估密钥
近似表示 G0·s²

第 1 对评估密钥
近似表示 G1·s²

第 2 对评估密钥
近似表示 G2·s²
```

---

# 8. 重线性化的核心计算

先将 (d_2) 分解：

[
d_2=\sum_jd_{2,j}G_j
]

然后分别乘对应的评估密钥。

计算第一条输出：

[
u_0=\sum_jd_{2,j}k_{0,j}
]

计算第二条输出：

[
u_1=\sum_jd_{2,j}k_{1,j}
]

现在检查：

[
u_0+u_1s
]

代入：

# [

\sum_jd_{2,j}k_{0,j}
+
\sum_jd_{2,j}k_{1,j}s
]

合并：

# [

\sum_jd_{2,j}(k_{0,j}+k_{1,j}s)
]

评估密钥满足：

[
k_{0,j}+k_{1,j}s\approx G_js^2
]

所以：

[
u_0+u_1s
\approx
\sum_jd_{2,j}G_js^2
]

而：

[
\sum_jd_{2,j}G_j=d_2
]

因此：

[
u_0+u_1s\approx d_2s^2
]

最终输出：

[
c'_0=d_0+u_0
]

[
c'_1=d_1+u_1
]

于是：

[
c'_0+c'_1s
\approx
d_0+d_1s+d_2s^2
]

---

# 9. 用数据流表示

输入是：

```text
Raw ciphertext
├── d0
├── d1
└── d2
```

首先只处理第三个组件：

```text
d2
 │
 ▼
分解
 │
 ├── d2,0
 ├── d2,1
 ├── d2,2
 └── ...
```

每一份分别乘评估密钥：

```text
d2,0 × (k0,0, k1,0)
d2,1 × (k0,1, k1,1)
d2,2 × (k0,2, k1,2)
...
```

分别累加：

```text
u0 = d2,0·k0,0 + d2,1·k0,1 + ...
u1 = d2,0·k1,0 + d2,1·k1,1 + ...
```

最后：

```text
c0' = d0 + u0
c1' = d1 + u1
```

输出：

```text
Relinearized ciphertext
├── c0'
└── c1'
```

---

# 10. 乘法评估密钥是怎样生成的

评估密钥需要私钥生成。

对于每个分解权重 (G_j)，密钥生成方构造一对：

[
(k_{0,j},k_{1,j})
]

使它满足：

[
k_{0,j}+k_{1,j}s
\approx
G_js^2
]

一种概念上的生成方式是：

1. 随机生成多项式 (a_j)；
2. 随机生成小噪声 (e_j)；
3. 计算：

[
b_j=G_js^2-a_js+e_j
]

然后设置：

[
k_{0,j}=b_j
]

[
k_{1,j}=a_j
]

检查：

[
k_{0,j}+k_{1,j}s
]

代入：

# [

G_js^2-a_js+e_j+a_js
]

中间两项抵消：

[
\approx G_js^2
]

剩下一个小噪声 (e_j)。

所以每一对评估密钥，本质上都是：

> 使用私钥 (s)，对某个加权后的 (s^2) 进行加密。

---

# 11. 评估密钥不等于私钥

服务器会获得：

```text
乘法评估密钥
```

但不应该获得：

```text
私钥 s
```

评估密钥允许服务器执行一个受限制的转换：

```text
s² 形式
→
s 形式
```

它不允许服务器直接解密任意密文。

可以把它理解成一种专用工具：

```text
它能完成指定的密文变换
但不能直接读取密文中的数据
```

不过评估密钥仍然属于敏感的密码学材料，不能简单地当作普通公开参数处理。

---

# 12. OpenFHE 中怎样生成乘法评估密钥

OpenFHE 中通常会在正式计算前执行类似：

```cpp
cc->EvalMultKeyGen(keyPair.secretKey);
```

输入是：

```text
私钥 s
```

生成并存储：

```text
乘法评估密钥
```

之后服务器执行：

```cpp
cc->EvalMult(ctA, ctB);
```

时，可以使用这把评估密钥完成重线性化。

如果没有生成乘法评估密钥，普通密文加法仍然可以执行，但高层密文乘法通常无法完整完成重线性化。

---

# 13. OpenFHE 的实际分解不是十进制拆位

前面的：

[
437=7+3\times10+4\times100
]

只是为了说明“分解”的思想。

OpenFHE 的 CKKS 密文已经是 RNS 表示：

```text
d2
├── q0 tower
├── q1 tower
├── q2 tower
├── q3 tower
└── ...
```

OpenFHE 常用的 `HYBRID` 密钥切换方法，会把这些 RNS tower 分成若干组。

例如：

```text
第 0 组：
q0, q1, q2

第 1 组：
q3, q4, q5

第 2 组：
q6, q7
```

每一组可以暂时理解成 (d_2) 的一个“分解块”。

所以在 OpenFHE 中，分解更像：

```text
按 tower 分组
```

而不是：

```text
把每个整数转换成十进制数字
```

这一点对加速器非常重要。

---

# 14. 为什么 OpenFHE 还会引入辅助模数 (P)

正常 CKKS 密文使用一组模数：

[
Q=q_0q_1\cdots q_{L-1}
]

也就是前面看到的普通 towers。

在 HYBRID 密钥切换内部，OpenFHE 通常还会临时引入另一组辅助模数：

[
P=p_0p_1\cdots
]

可以先把两者理解成：

```text
Q：
密文正常存储和计算使用的模数集合

P：
只在密钥切换内部临时使用的辅助模数集合
```

于是重线性化的中间计算会在：

[
QP
]

这一套更大的模数空间中进行。

使用 (P) 的目的，可以暂时理解为：

> 给密钥切换提供更宽的中间计算空间，使分解、乘加和舍入更容易控制。

完成之后，再把结果从：

[
QP
]

降回：

[
Q
]

这个过程后面会单独详细拆解。

---

# 15. OpenFHE HYBRID 重线性化的概念流程

不考虑具体公式时，可以先看成六步。

## 第一步：取出 (d_2)

```text
(d0, d1, d2)
         │
         ▼
        d2
```

## 第二步：把 (d_2) 按 RNS tower 分组

```text
d2
├── 分组 0
├── 分组 1
└── ...
```

## 第三步：把每个分组扩展到更大的 (QP) 模数空间

```text
Q 中的部分 towers
        │
        ▼
扩展到 QP
```

这个操作后面称为：

> **ModUp，模数基扩展。**

## 第四步：与评估密钥执行乘加

每个分组分别与对应的评估密钥相乘：

```text
分解块 × 评估密钥
```

然后累加形成两条结果：

```text
u0_QP
u1_QP
```

## 第五步：从 (QP) 降回 (Q)

```text
(u0_QP, u1_QP)
        │
        ▼
      ModDown
        │
        ▼
(u0_Q, u1_Q)
```

## 第六步：加回原来的 (d_0,d_1)

```text
c0' = d0 + u0_Q
c1' = d1 + u1_Q
```

最终得到二组件密文。

---

# 16. 重线性化不会改变什么

重线性化主要改变：

```text
密文组件数量
3 → 2
```

它通常不会负责降低 scale。

也就是说：

```text
输入 scale：约 Δ²
输出 scale：仍约 Δ²
```

scale 降低是后续：

```text
rescale
```

负责的。

同样，重线性化本身通常不会主动丢弃正常的 (Q) tower。内部虽然会临时使用辅助模数 (P)，最终仍然返回当前 (Q) 层级下的密文。

因此必须区分：

```text
重线性化：
处理多出来的密文组件

rescale：
处理过大的 scale，并消耗模数层级
```

---

# 17. 重线性化会引入额外误差

评估密钥中的关系不是严格的：

[
k_{0,j}+k_{1,j}s=G_js^2
]

而是：

[
k_{0,j}+k_{1,j}s
\approx
G_js^2
]

因为评估密钥生成时也加入了安全噪声。

所以重线性化会向结果中加入一些新的误差。

但参数选择正确时，这些误差相对于 scale 足够小，不会破坏最终有效结果。

---

# 18. 为什么评估密钥很大

普通密文只有两个 DCRTPoly：

```text
c0
c1
```

乘法评估密钥则可能包含多组：

```text
第 0 组：(k0,0, k1,0)
第 1 组：(k0,1, k1,1)
第 2 组：(k0,2, k1,2)
...
```

而且这些多项式通常在：

[
QP
]

模数空间中表示。

所以单个评估密钥可能比普通密文大很多。

从内存角度看：

```text
普通密文：
2 × Q-space DCRTPoly

乘法评估密钥：
多个 × 2 × QP-space DCRTPoly
```

因此重线性化常常需要读取大量评估密钥数据。

---

# 19. 从加速器角度，重线性化为什么昂贵

原始密文乘法主要是规则的逐位置模乘：

```text
a0b0
a0b1
a1b0
a1b1
```

重线性化则包含更多类型的操作：

```text
d2 分解
RNS 模数基扩展
NTT / INTT
大量评估密钥读取
逐位置乘加
模数基缩减
最终加回 d0、d1
```

尤其是评估密钥：

* 体积大；
* 通常不能全部放入片上 SRAM；
* 需要从外部内存流式读取；
* 每个分解块对应不同的密钥数据。

所以重线性化经常同时受到：

```text
计算吞吐
+
外部内存带宽
```

限制。

---

# 20. 重线性化硬件数据流

可以暂时画成：

```text
                  ┌───────────────────────┐
                  │                       ▼
d2 ──► 分解 ──► ModUp ──► 与评估密钥乘加 ──► 累加
                  ▲                         │
                  │                         │
           评估密钥流式读取                 │
                                            ▼
                                         ModDown
                                            │
                    ┌───────────────────────┴─────────┐
                    ▼                                 ▼
                 得到 u0                           得到 u1
                    │                                 │
d0 ───────────────► 加法             d1 ───────────► 加法
                    │                                 │
                    ▼                                 ▼
                   c0'                               c1'
```

输出：

```text
Ciphertext
├── c0'
└── c1'
```

---

# 本段必须留下的结论

## 结论一

重线性化的目标是：

[
(d_0,d_1,d_2)
\longrightarrow
(c'_0,c'_1)
]

同时保持：

[
c'_0+c'_1s
\approx
d_0+d_1s+d_2s^2
]

## 结论二

乘法评估密钥帮助服务器把：

[
s^2
]

相关的数据转换回：

[
s
]

相关的数据。

## 结论三

真实算法会先把 (d_2) 分解成多个较小部分，再分别与多组评估密钥相乘并累加。

## 结论四

OpenFHE 的 HYBRID 方法主要按 RNS tower 分组，并在密钥切换内部临时使用辅助模数 (P)。

## 结论五

重线性化主要完成：

```text
3 个组件 → 2 个组件
```

它不负责把 scale 从 (\Delta^2) 降回 (\Delta)。

下一段只讲：

> **Rescale：为什么乘法后要近似除以一个模数，以及为什么这个操作会删除一个 tower。**



目前已经讲完 **10 个部分**，暂停点位于：

> **密文乘法完成重线性化，下一步准备讲 Rescale。**

# 已完成内容

1. **CKKS 的目标**
   在密文上进行近似小数和向量计算；解释了 slot、scale 和整体数据流。

2. **CKKS 编码**
   小数 slot → 打包变换 → 乘 scale → 舍入 → 明文多项式。

3. **DCRTPoly 与 RNS**
   大模数 (Q) 拆成多个小模数 (q_i)；一个 tower 对应一个模数下的多项式。

4. **NTT / INTT**
   系数形式与 `EVALUATION` 形式；为什么 NTT 能把多项式乘法变成逐点模乘。

5. **密钥生成**
   私钥 (s)、公钥 ((b,a))，以及：

   [
   b+as=e
   ]

6. **公钥加密**
   明文 (m) 如何变成两个密文组件：

   [
   c_0=bv+e_0+m,\qquad c_1=av+e_1
   ]

7. **解密、解码和密文加法**
   包括完整的：

   ```text
   DCRTPoly
   → INTT
   → CRT 合并
   → 有符号恢复
   → 除以 scale
   → 解包
   → slot
   ```

8. **密文乘明文**
   两个密文组件分别乘明文多项式；解释了乘法后 scale 相乘。

9. **密文乘密文**
   原始二组件密文相乘后产生三个组件：

   [
   d_0=a_0b_0
   ]

   [
   d_1=a_0b_1+a_1b_0
   ]

   [
   d_2=a_1b_1
   ]

10. **重线性化**
    三组件密文如何通过乘法评估密钥恢复为两个组件；初步介绍了 OpenFHE HYBRID key switching 中的分解、(P) 模数、ModUp 和 ModDown。

---

# 尚未讲完的核心内容

## 第一部分：CKKS 基础算法剩余内容

### 11. Rescale

需要解释：

```text
scale：Δ² → 约 Δ
tower 数量：L → L-1
```

以及为什么删除最后一个模数 (q_l) 近似等价于除以 (q_l)。

这是当前下一节。

### 12. Level 和模数链

需要把这些概念连起来：

* (Q=q_0q_1\cdots q_{L-1})；
* level；
* tower 数量；
* multiplicative depth；
* 剩余可执行乘法次数；
* `LevelReduce` 与 `Rescale` 的区别。

### 13. Scale 对齐和 Level 对齐

解释为什么两个密文做加法或乘法前，必须让：

* tower 集合兼容；
* level 兼容；
* scale 接近；
* `noiseScaleDeg` 兼容。

以及 OpenFHE 的自动调整逻辑。

### 14. Rotation

解释：

```text
[x0, x1, x2, x3]
        ↓ Rotate
[x1, x2, x3, x0]
```

以及为什么 rotation 不是简单修改地址，而是：

```text
多项式 automorphism
+
key switching
```

### 15. 一般 Key Switching

重线性化只是 key switching 的一种用途。

还需要系统讲清：

```text
使用旧秘密关系的密文
        ↓
key switching
        ↓
使用新秘密关系的密文
```

### 16. HYBRID Key Switching 的完整数据流

当前只讲了概念轮廓，尚未展开：

```text
RNS 分组
→ digit decomposition
→ Q 到 QP 的 ModUp
→ 与 evaluation key 执行 MAC
→ QP 到 Q 的 ModDown
→ 合并输出
```

这部分通常是 CKKS 加速器最重要的章节之一。

---

## 第二部分：完整 CKKS 运算流程

### 17. 完整 EvalMult 流程

需要把前面的内容真正串起来：

```text
输入层级对齐
→ 原始密文乘法
→ 重线性化
→ Rescale
→ 元数据更新
→ 输出密文
```

### 18. 一个完整计算图示例

例如：

[
y=x^2+\operatorname{Rotate}(x,1)\cdot w
]

逐步跟踪：

* 密文组件数量；
* tower 数量；
* level；
* scale；
* 需要的评估密钥；
* 每一步数据格式。

### 19. 噪声和精度管理

项目级需要知道：

* 编码误差；
* 加密噪声；
* key switching 噪声；
* rescale 舍入误差；
* 乘法误差传播；
* 最终可用精度。

不需要证明安全性，但需要知道什么时候结果会失效。

---

## 第三部分：OpenFHE 特定内容

### 20. OpenFHE 参数生成

包括：

* `ringDim`；
* `multiplicativeDepth`；
* `scalingModSize`；
* `firstModSize`；
* `batchSize`；
* `digitSize`；
* `numLargeDigits`；
* `ScalingTechnique`；
* `KeySwitchTechnique`。

### 21. OpenFHE 对象与元数据

需要整理：

```text
CryptoContext
Plaintext
Ciphertext
DCRTPoly
CryptoParametersCKKSRNS
EvalKey
```

以及密文中的：

```text
level
scalingFactor
noiseScaleDeg
slots
keyTag
```

### 22. OpenFHE 调用链

从高层接口追到具体算子，例如：

```text
EvalMult
→ level/scale adjustment
→ multiplication core
→ key switching
→ rescale
```

需要明确哪些步骤由 OpenFHE 自动执行。

### 23. Scaling Technique 差异

例如不同自动缩放策略下：

* 何时 rescale；
* 是否延迟 rescale；
* scale 如何更新；
* level 如何对齐。

---

## 第四部分：高级 CKKS

### 24. Hoisting

当同一个密文执行多个 rotation 时，如何复用 key-switching 的分解和 ModUp。

### 25. Bootstrapping

完整流程尚未讲：

```text
Modulus Raise
→ CoeffToSlots
→ 近似模约减
→ SlotsToCoeffs
→ 恢复可用层级
```

如果加速器不支持 bootstrapping，这章可以后置。

---

## 第五部分：加速器设计

这部分基本尚未正式展开。

需要覆盖：

### 26. 核心计算单元

* 模加减；
* 模乘与模约减；
* NTT/INTT；
* pointwise multiply/MAC；
* RNS basis conversion；
* automorphism；
* 随机采样。

### 27. 数据布局

例如：

```text
ciphertext[component][tower][NTT_index]
```

并比较：

* tower-major；
* coefficient-major；
* 多 bank SRAM；
* NTT 原地和非原地布局。

### 28. 存储和带宽模型

需要计算：

* 一个 DCRTPoly 的尺寸；
* 一个密文的尺寸；
* evaluation key 的尺寸；
* 每种算子的读取量和写入量；
* SRAM 容量需求；
* DRAM 带宽需求。

### 29. 算子性能模型

对这些算子建立 cycle 模型：

* NTT；
* ciphertext addition；
* ciphertext-plaintext multiplication；
* raw ciphertext multiplication；
* key switching；
* rescale；
* rotation。

### 30. 融合与优化

例如：

```text
RawMult + Relinearization
Relinearization + Rescale
INTT + Basis Conversion + NTT
多个 rotation 的 hoisting
```

### 31. OpenFHE 与硬件接口

需要定义：

* command descriptor；
* 参数表；
* 模数表；
* twiddle 表；
* evaluation key 地址；
* ciphertext metadata；
* DMA 数据格式；
* CPU 与加速器职责划分。

### 32. 正确性验证

包括：

* 与 OpenFHE CPU 结果逐 tower 对比；
* NTT/INTT 单元测试；
* 模数转换测试；
* 密文级解密误差；
* 不同 level 和参数组合；
* 边界值与溢出检查。

---

# 当前完成度

按照不同目标衡量，完成度不同。

## 只理解 CKKS 基本原理

目前约完成：

[
60%\sim65%
]

编码、RNS、NTT、密钥、加密以及三种基础运算都已经建立。

## 理解完整的 OpenFHE CKKS 算法

目前约完成：

[
40%\sim45%
]

尚缺 Rescale、Rotation、完整 HYBRID Key Switching、参数与自动 scale 管理。

## 达到“可以设计 CKKS 加速器”的交接程度

目前约完成：

[
25%\sim30%
]

因为最关键的工程内容仍未展开：

* 精确算子数据流；
* evaluation key 数据结构；
* RNS 基转换；
* 内存布局；
* 带宽与周期模型；
* OpenFHE 调用链；
* 硬件接口和验证方案。

---

# 建议交接文档记录的暂停位置

```text
当前进度：
已完成 CKKS 从编码、RNS/NTT、密钥生成、加密，到密文加法、
密文-明文乘法、密文-密文原始乘法及重线性化的入门讲解。

当前暂停点：
重线性化完成。

下一节：
Rescale，以及 scale、level、模数链和 tower 删除之间的关系。

后续重点：
完整 HYBRID Key Switching、Rotation、OpenFHE 自动缩放机制，
以及 CKKS 加速器的数据布局、带宽和周期模型。
```


# 第 11 段：Rescale——为什么 CKKS 乘法后必须“缩小”，以及它为什么会消耗一个 tower

这一段非常关键。

前面已经讲了：

密文乘法：

[
ct_A\times ct_B
]

会导致：

1. 密文组件增加：

```text id="c9f6jz"
(c0,c1)
        ↓
(d0,d1,d2)
```

然后通过重线性化：

```text id="4l0b3g"
3 components
        ↓
2 components
```

但是还有一个问题：

> scale 爆炸。

这就是 Rescale 负责解决的问题。

---

# 1. 先回忆 CKKS 的 scale

CKKS 是近似计算。

用户输入：

[
x=1.234
]

不能直接存浮点数。

所以编码时：

[
x
]

乘一个大整数：

[
\Delta
]

例如：

[
\Delta=2^{40}
]

得到：

[
1.234\times2^{40}
]

然后舍入成整数。

所以密文内部实际保存的是：

[
m\Delta
]

而不是：

[
m
]

---

# 2. 加法为什么没有问题

假设：

[
x=1.2
]

[
y=3.4
]

scale：

[
\Delta=1000
]

内部：

```text id="1e0fcn"
x:
1200

y:
3400
```

相加：

[
1200+3400=4600
]

解码：

[
4600/1000=4.6
]

正确。

所以加法：

```text id="9x8iv6"
scale 不变
```

---

# 3. 乘法为什么产生 scale 问题

现在乘法：

[
x\times y
]

内部：

[
(x\Delta)(y\Delta)
]

展开：

[
xy\Delta^2
]

注意：

不是：

[
xy\Delta
]

而是：

[
\Delta^2
]

例如：

[
\Delta=1000
]

两个数：

[
1.2
]

和：

[
3
]

内部：

```text id="kgyf5b"
1200

3000
```

相乘：

[
1200\times3000
==============

3,600,000
]

真实结果：

[
1.2\times3=3.6
]

但是当前 scale：

[
1000^2=1,000,000
]

所以：

[
3,600,000/1,000,000=3.6
]

数学正确。

但是问题来了：

---

# 4. 连续乘法会怎样

假设连续计算：

[
x^4
]

第一次：

[
x^2
]

scale：

[
\Delta^2
]

第二次：

[
x^4
]

scale：

[
\Delta^4
]

如果：

[
\Delta=2^{40}
]

那么：

第一次：

[
2^{80}
]

第二次：

[
2^{160}
]

而 CKKS 底层可用整数空间：

[
Q
]

是有限的。

所以：

```text id="c2mw3f"
scale 会不断增长

↓

占用越来越大的模数空间

↓

最终无法表示
```

因此必须定期缩小 scale。

---

# 5. Rescale 的直观目标

乘法后：

[
xy\Delta^2
]

希望恢复：

[
xy\Delta
]

怎么办？

很自然：

除以：

[
\Delta
]

得到：

[
xy\Delta
]

所以：

```text id="ddsp7u"
乘法：

Δ → Δ²


Rescale：

Δ² → Δ
```

---

# 6. 但是 CKKS 不能真的做普通除法

因为底层不是普通整数。

密文内部：

```text id="l8x8qc"
DCRTPoly
├── q0 tower
├── q1 tower
├── q2 tower
└── ...
```

每个 tower 都是在：

[
q_i
]

下表示。

也就是说：

一个整数：

[
A
]

实际上保存成：

[
(A\bmod q_0,
A\bmod q_1,
...)
]

现在想除：

[
A/\Delta
]

不能直接：

```text id="7ph6jh"
每个 tower：
A_i / Δ
```

因为模整数里面没有普通除法。

---

# 7. CKKS 的关键技巧：利用最后一个模数

CKKS 设计了一种巧妙方式。

假设当前模数：

[
Q=q_0q_1q_2q_3
]

经过一次 rescale：

去掉最后一个：

[
q_3
]

变成：

[
Q'=q_0q_1q_2
]

直观上：

```text id="1e1n0v"
原来：

q0 × q1 × q2 × q3


rescale 后：

q0 × q1 × q2
```

也就是：

> 删除一个 tower。

---

# 8. 为什么删除一个 tower 等价于除以一个数

假设一个整数：

[
A
]

实际上接近：

[
m\Delta^2
]

并且最后一个模数：

[
q_L
]

被选择接近：

[
\Delta
]

那么：

[
\frac{A}{q_L}
]

约等于：

[
m\Delta
]

所以：

删除最后一个模数 tower：

≈

除以一个 scale 大小的数。

---

# 9. 一个简单数字例子

假设：

[
\Delta=1000
]

乘法之后：

[
A=3.6\times1000^2
]

即：

[
A=3,600,000
]

现在选择一个 rescale 模数：

[
q_L=1000
]

执行：

[
A/q_L
]

得到：

[
3600
]

新的 scale：

[
1000
]

所以：

[
3600/1000=3.6
]

恢复正确规模。

---

真实 CKKS 中：

[
q_L
]

不是简单等于 1000。

通常是一个几十 bit 的质数，例如：

[
50\sim60
]

bit。

它接近：

[
\Delta
]

的大小。

---

# 10. Rescale 后为什么减少 tower

假设：

Rescale 前：

```text id="w7h1a9"
DCRTPoly

Tower 0 : q0
Tower 1 : q1
Tower 2 : q2
Tower 3 : q3
```

执行 rescale：

删除：

[
q_3
]

之后：

```text id="uh7x8f"
DCRTPoly

Tower 0 : q0
Tower 1 : q1
Tower 2 : q2
```

所以：

```text id="zqz9c4"
level:
下降 1
```

这就是为什么 CKKS 有：

> multiplicative depth

概念。

---

# 11. Level 到底是什么

现在可以精确定义：

Level 表示：

> 当前密文还剩多少模数层可以使用。

例如初始：

```text id="x7p3w3"
Q =
q0 q1 q2 q3 q4 q5
```

有：

6 个 tower。

经过：

一次 rescale：

```text id="4akjyo"
q0 q1 q2 q3 q4
```

再一次：

```text id="w4uj7z"
q0 q1 q2 q3
```

所以：

```text id="d7h0rr"
乘法深度增加

↓

level 消耗
```

---

# 12. 为什么 CKKS 参数要提前设计 depth

例如一个神经网络：

[
y=x^4
]

需要：

```text id="oqgbz6"
x
 |
乘法
 |
x²
 |
rescale
 |
乘法
 |
x⁴
 |
rescale
```

需要至少：

2 层 modulus chain。

如果参数只有：

```text id="3dj7si"
q0 q1
```

那么：

执行几次乘法后：

没有 tower 可以删除。

计算就无法继续。

所以 OpenFHE 需要用户提前告诉它：

```cpp
MultiplicativeDepth
```

也就是：

> 预计需要多少次乘法层。

然后自动生成足够长的 modulus chain。

---

# 13. Rescale 的实际数据流

从高层看：

```text id="9y3d0f"
密文乘法输出

scale:
Δ²

tower:
q0 q1 q2 q3


        |
        ▼


Rescale


        |
        ▼


scale:
Δ

tower:
q0 q1 q2
```

---

# 14. 从 OpenFHE 角度

OpenFHE 中：

CKKS 默认会自动管理 scaling。

例如：

```cpp
cc->EvalMult(ct1, ct2);
```

内部可能执行：

```text id="a7w8v1"
Raw multiplication

↓

Relinearization

↓

AdjustScale

↓

ModReduce / Rescale
```

用户通常不需要手动调用。

但理解加速器时必须拆开。

因为硬件看到的是：

```text id="j4yk0d"
乘法单元

↓

Key switching 单元

↓

RNS reduction 单元

↓

Scale adjustment 单元
```

---

# 15. Rescale 和 ModDrop 的区别

这里容易混。

## ModDrop

简单理解：

```text id="33q6x8"
删除不用的最高模数
```

目的：

减少数据大小。

---

## Rescale

目的：

```text id="v6x53j"
降低 scale
```

但是实现过程中：

通常伴随：

```text id="jp5xha"
删除一个模数
```

所以两者相关但不是同一个概念。

---

# 16. 对 RVV 加速器最重要的部分

现在进入你的方向。

Rescale 不是单纯删除数组。

因为：

```text id="9gd4q4"
q0 q1 q2 q3

↓

q0 q1 q2
```

前面的 tower 需要重新计算。

核心步骤通常包括：

## 1. 除最后一个模数

需要：

[
x/q_L
]

的近似计算。

涉及：

* 模乘；
* 常数乘；
* 舍入。

---

## 2. RNS base conversion

需要从：

[
Q
]

表示：

转成：

[
Q/q_L
]

表示。

这类似：

```text id="81b2us"
多个 tower

↓

少一个 tower
```

需要跨 tower 信息。

---

## 3. 写回新的 DCRTPoly

从：

```text id="7p8d5z"
[L towers]
```

变成：

```text id="e1y0qp"
[L-1 towers]
```

---

# 17. RVV 映射分析

Rescale 和前面的 pointwise multiply 不一样。

密文乘法：

```text id="h1fhf7"
tower 内独立
index 内独立
```

天然 SIMD。

但是 Rescale：

需要：

```text id="7nb6d1"
多个 tower 之间通信
```

因此困难更多。

---

## 可能的数据布局

例如：

```text id="0lx63q"
DCRTPoly

tower-major:

q0:
[a0 a1 a2 ...]

q1:
[b0 b1 b2 ...]

q2:
[c0 c1 c2 ...]
```

Rescale 需要同时访问：

```text id="1m3zv0"
q0[index]
q1[index]
q2[index]
q3[index]
```

因此：

tower-major 对普通 NTT 好。

但对 base conversion：

可能需要：

```text id="xj23uj"
transpose
```

---

# 18. 可能的 RVV 自定义指令点

Rescale 可能需要：

### 向量 Montgomery multiply

```text
vmodmul
```

### 向量 multiply-add

```text
vmac.mod
```

### 向量 RNS reduction

例如：

```text
vrescale
```

输入：

```text
q0,q1,q2,q3 residue
```

输出：

```text
q0,q1,q2 residue
```

这种可能非常适合做领域扩展。

---

# 19. 本段必须留下的结论

## 结论一

CKKS 乘法导致：

[
\Delta\rightarrow\Delta^2
]

Rescale 负责：

[
\Delta^2\rightarrow\Delta
]

---

## 结论二

Rescale 通常通过：

> 删除一个模数 tower

实现 scale 降低。

---

## 结论三

Level 表示：

> 当前还剩多少模数层。

每次 rescale：

```text
tower 数量 -1
level -1
```

---

## 结论四

Rescale 比普通逐点乘法复杂，因为它需要：

* RNS 基转换；
* tower 间通信；
* 舍入。

---

## 结论五（对 RVV 最重要）

Rescale 是第一个明显“不完全 SIMD”的 CKKS 算子。

它要求：

```text id="zhqf4j"
tower 内向量计算
+
tower 间数据交换
```

因此很可能决定你的 RVV 扩展是否需要专门支持：

* RNS conversion；
* modular reduction；
* cross-lane communication。

下一段继续讲：

> **Level、modulus chain、scale 对齐，以及 OpenFHE 为什么能自动决定什么时候 rescale。**

这部分会直接连接到 OpenFHE 的参数设计和编译器/运行时控制。



# 第 12 段：Level、Modulus Chain、Scale 对齐——CKKS 为什么能连续计算很多层

上一段讲了：

* 乘法让 scale：

[
\Delta\rightarrow\Delta^2
]

* Rescale：

[
\Delta^2\rightarrow\Delta
]

* 同时消耗一个 tower。

这一段把几个经常混淆的概念串起来：

```text id="n3k8pa"
Modulus Chain
        ↓
Tower
        ↓
Level
        ↓
Scale
        ↓
计算调度
```

这几个概念是理解 OpenFHE 自动管理 CKKS 的基础。

---

# 1. 什么是 Modulus Chain

先回忆 CKKS 的模数：

[
Q
]

不是一个单独的大整数，而是多个小质数相乘：

[
Q=q_0q_1q_2...q_L
]

例如：

```text id="9g1fca"
Q:

q0 × q1 × q2 × q3 × q4 × q5
```

这串模数叫：

> modulus chain（模数链）

可以把它理解成：

> CKKS 计算过程中逐渐消耗的“计算寿命”。

---

# 2. 为什么需要多个 q

如果只有一个大模数：

[
Q
]

那么：

* RNS 不方便；
* NTT 不方便；
* 模乘硬件困难。

所以工程实现拆成：

```text id="u7p2n8"
一个大整数

↓

多个小模数 tower
```

每个：

[
q_i
]

对应一个 tower。

---

# 3. Tower 是什么

在 OpenFHE 中，一个 `DCRTPoly`：

不是：

```text
一个数组
```

而是：

```text id="q8i3dg"
DCRTPoly

tower 0:
mod q0
[a0 a1 a2 ...]

tower 1:
mod q1
[b0 b1 b2 ...]

tower 2:
mod q2
[c0 c1 c2 ...]

...
```

所以：

```text id="wxm4wv"
一个 tower
=
一个模数下的多项式表示
```

---

# 4. Level 是什么

现在定义 Level。

假设初始：

```text id="7e9y3h"
Level 0

q0
q1
q2
q3
q4
q5
```

经过一次 rescale：

删除：

[
q_5
]

剩：

```text id="pyj3wq"
Level 1

q0
q1
q2
q3
q4
```

再一次：

```text id="2v3g0m"
Level 2

q0
q1
q2
q3
```

所以：

Level 本质表示：

> 已经消耗掉多少模数层。

---

# 5. 为什么叫“消耗层”

CKKS 中：

```text id="n1cl1f"
乘法

↓

scale 增长

↓

rescale

↓

删除一个 q
```

所以：

一次有效乘法通常对应：

```text id="1h2q3u"
消耗一个 level
```

例如：

计算：

[
x^8
]

可以这样：

[
x
]

第一次：

[
x^2
]

第二次：

[
x^4
]

第三次：

[
x^8
]

需要：

```text id="o4j1eg"
3 次乘法

≈

3 层 modulus chain
```

---

# 6. Multiplicative Depth 是什么

这是 OpenFHE 参数中非常重要的东西。

例如：

```cpp
id="xk7j4f"
parameters.SetMultiplicativeDepth(5);
```

意思不是：

> 可以做 5 次普通乘法。

更准确：

> 给 CKKS 预留足够的 modulus chain，使计算图拥有约 5 层乘法深度。

例如：

神经网络：

```text id="48fl8r"
x
 |
Linear
 |
Square
 |
Linear
 |
Square
 |
Output
```

里面真正消耗层的是：

```text id="f1wqk8"
Square
```

也就是乘法。

---

# 7. 为什么不能无限增加 modulus chain

直接想：

> 那我多放几个 q 不就好了？

问题是：

## 第一：密文变大

密文大小：

[
\propto L
]

tower 越多：

```text id="k9z0g1"
内存越大
```

例如：

原来：

```text id="s2twcg"
6 towers
```

变：

```text id="bq5qyu"
20 towers
```

密文可能膨胀数倍。

---

## 第二：安全参数限制

CKKS 的安全性与：

[
Q
]

大小有关。

如果：

[
Q
]

太大：

可能降低安全强度。

所以：

```text id="p6y2yk"
更多计算深度

↓

更大的 Q

↓

需要更大的 ring dimension
```

例如：

[
N=16384
]

可能升级到：

[
N=32768
]

---

## 第三：硬件成本

对于你的 RVV 加速器：

tower 越多：

意味着：

更多：

* 数据；
* load/store；
* NTT 工作量；
* evaluation key。

---

# 8. Scale 和 Level 是两个不同东西

这个非常容易混。

---

## Scale

表示：

> 当前数值被放大了多少倍。

例如：

[
\Delta=2^{40}
]

---

## Level

表示：

> 当前还剩多少模数层。

例如：

```text id="dy6l8x"
q0 q1 q2 q3 q4

↓

q0 q1 q2

```

---

二者关系：

```text id="7m3w9q"
乘法

scale ↑


rescale

level ↓
```

但是：

不是：

```text id="4hx5jz"
scale = level
```

它们是两个维度。

---

# 9. 为什么加法需要 scale 对齐

考虑：

密文 A：

[
m_A\Delta
]

密文 B：

[
m_B\Delta^2
]

如果直接加：

[
m_A\Delta+m_B\Delta^2
]

解码除：

[
\Delta
]

得到：

[
m_A+m_B\Delta
]

完全错误。

因为：

两个密文的“单位”不同。

类似：

```text id="8jv4nb"
1 米 + 5 厘米
```

不能直接把数字：

```text
1 + 5
```

当结果。

---

# 10. CKKS 加法前需要做什么

假设：

```text id="5fr0o1"
ctA:

scale = 2^40

level = 3


ctB:

scale = 2^50

level = 3
```

不能直接：

[
ctA+ctB
]

需要先调整：

```text id="9my6na"
scale 对齐
```

使：

[
scale_A\approx scale_B
]

然后：

```text id="6f4dbp"
component-wise add
```

---

# 11. Level 对齐也很重要

假设：

```text id="zpq5a3"
ctA:

q0 q1 q2 q3


ctB:

q0 q1 q2
```

它们表示的数据范围不同。

一个还拥有：

[
q_3
]

另一个已经没有。

不能直接相加。

需要：

```text id="26i3dk"
ctA

↓

删除 q3

↓

变成 q0 q1 q2
```

这个过程叫：

> ModReduce / LevelReduce

---

# 12. OpenFHE 为什么能自动处理这些

用户写：

```cpp id="0dwv2p"
cc->EvalAdd(ctA, ctB);
```

OpenFHE 内部会检查：

```text id="58s7xh"
两个 ciphertext

是否：

same level?

same scale?

same modulus chain?
```

如果不一致：

可能执行：

```text id="6uy3pm"
调整 level

调整 scale

然后 add
```

所以用户感觉：

```text id="j1j8e4"
密文像普通数字一样相加
```

但内部做了很多管理。

---

# 13. OpenFHE 中的 metadata 为什么重要

之前提到：

Ciphertext 不只有：

```text id="4k2dpu"
c0
c1
```

还有：

```text id="q4tr8w"
level

scalingFactor

noiseScaleDeg

slots

keyTag
```

这些不是装饰。

例如：

执行：

```cpp
EvalAdd(ct1, ct2)
```

需要知道：

```text id="f72mgi"
ct1:
scale?
level?

ct2:
scale?
level?
```

否则不知道能不能相加。

---

# 14. 对 RVV 加速器有什么意义

这里开始和你的方向直接相关。

一个 CKKS 加速器不能只接受：

```text id="h2v6sl"
pointer to ciphertext
```

它必须知道：

```text id="qf8h5v"
ciphertext metadata
```

例如：

```c
struct CKKSContext {

    int level;

    int numTowers;

    uint64_t modulus[];

    uint64_t scale;

};
```

硬件需要知道：

## 当前 tower 数

决定：

```text id="9ccz2f"
循环多少次
```

---

## 当前 modulus

决定：

```text id="31y3d0"
使用哪个 q

Barrett 常数

Montgomery 参数
```

---

## scale 状态

决定：

是否需要：

```text id="9q8kdr"
rescale
```

---

# 15. RVV 数据布局问题

假设：

```text id="3q8n7k"
Ciphertext:

component
  |
  tower
    |
    coefficient
```

即：

```c
ct[component][tower][index]
```

那么：

执行：

```text id="m2z4x9"
EvalAdd
```

很简单：

```c
for tower:
    for index:
        vector_add
```

---

但是：

执行：

```text id="s8v0gh"
Rescale
```

需要：

同时访问：

```text id="m8n1jx"
tower0[index]
tower1[index]
tower2[index]
tower3[index]
```

所以：

数据布局会影响性能。

---

# 16. 一个重要的硬件设计观点

CKKS 不是：

```text id="j6b3cp"
大量独立向量计算
```

它是：

```text id="1b8f0r"
阶段 A:
高度 SIMD

例如：
NTT butterfly


阶段 B:
跨 tower

例如：
Rescale / KeySwitch


阶段 C:
大规模内存流

例如：
Evaluation Key
```

所以 RVV 扩展不能只优化：

```text id="3p8d5k"
vector multiply
```

还要考虑：

```text id="5r1m7z"
RNS 数据交换
```

---

# 17. 本段必须留下的结论

## 结论一

Modulus Chain：

[
Q=q_0q_1...q_L
]

是 CKKS 的计算资源。

---

## 结论二

Tower：

> 一个模数 (q_i) 下的多项式表示。

---

## 结论三

Level：

> 已经消耗掉多少 modulus layer。

---

## 结论四

Scale：

> 当前数值放大倍数。

它和 level 是不同概念。

---

## 结论五（对 RVV 最重要）

CKKS 算子可以分：

```text
容易 SIMD：
- NTT
- pointwise multiply
- add


困难：
- rescale
- key switching
- rotation
```

困难部分主要因为：

> tower 之间存在数据依赖。

---

下一段进入：

# 第 13 段：Rotation——为什么移动一个 slot 需要密钥切换

这会第一次把：

```text
automorphism
+
key switching
+
evaluation key
```

三个概念真正连起来。

对于 CKKS 加速器来说，rotation 是非常重要的一类 workload，因为很多隐私机器学习和矩阵计算都会大量使用它。



# 第 13 段：Rotation——为什么移动 slot 需要密钥切换

这一段讲 CKKS 中非常常用的操作：

```text
[x0, x1, x2, x3]
        │
        ▼ Rotate left 1
[x1, x2, x3, x0]
```

OpenFHE 中通常写成：

```cpp
auto rotated = cc->EvalRotate(ciphertext, 1);
```

在 OpenFHE 里：

* 正索引表示向左旋转；
* 负索引表示向右旋转。([GitHub][1])

看起来只是移动数组位置，但密文中的 slot 并不是一段可以直接访问的普通数组。

所以底层实际需要：

```text
多项式变换 automorphism
          +
密钥切换 key switching
```

---

# 1. 先看 Rotation 的使用效果

假设一个密文加密了：

```text
[10, 20, 30, 40]
```

执行：

```cpp
auto ctLeft = cc->EvalRotate(ct, 1);
```

解密后近似得到：

```text
[20, 30, 40, 10]
```

执行：

```cpp
auto ctRight = cc->EvalRotate(ct, -1);
```

解密后近似得到：

```text
[40, 10, 20, 30]
```

这是循环旋转：

```text
移出一端的元素
会从另一端重新进入
```

---

# 2. Rotation 为什么有用

CKKS 的加法和乘法都是逐 slot 进行的。

例如：

```text
[a0, a1, a2, a3]
        +
[b0, b1, b2, b3]
```

只能得到：

```text
[a0+b0, a1+b1, a2+b2, a3+b3]
```

不同 slot 之间默认不会交流。

但很多算法需要跨 slot 计算。

例如求和：

[
a_0+a_1+a_2+a_3
]

可以通过 rotation 完成。

初始：

```text
ct = [a0, a1, a2, a3]
```

向左旋转 1：

```text
rot1 = [a1, a2, a3, a0]
```

相加：

```text
ct + rot1
=
[a0+a1, a1+a2, a2+a3, a3+a0]
```

再配合其他旋转和加法，可以让每个位置得到所有 slot 的和。

所以 rotation 常用于：

* 向量求和；
* 点积；
* 矩阵与向量乘法；
* 卷积；
* 神经网络线性层；
* slot 数据重排。

---

# 3. 为什么不能直接移动密文数组

一个密文是：

```text
Ciphertext
├── c0：DCRTPoly
└── c1：DCRTPoly
```

每个 `DCRTPoly` 又是：

```text
DCRTPoly
├── q0 tower
├── q1 tower
├── q2 tower
└── ...
```

每个 tower 内部是一条长度为 (N) 的多项式数组。

但是：

```text
slot 0
slot 1
slot 2
slot 3
```

并不直接对应：

```text
多项式系数 0
多项式系数 1
多项式系数 2
多项式系数 3
```

编码时，slot 已经经过了打包变换。

因此：

> slot 的位置和多项式数组的物理位置不是同一套编号。

如果直接把：

```text
c0[index]
c1[index]
```

整体循环移位一个位置，通常不会得到 slot 旋转。

---

# 4. CKKS 使用一种特殊的多项式变换

回忆一个多项式：

[
p(X)=p_0+p_1X+p_2X^2+\cdots
]

CKKS 可以对它进行一种代换：

[
X\longrightarrow X^k
]

也就是：

[
p(X)\longrightarrow p(X^k)
]

例如：

[
p(X)=p_0+p_1X+p_2X^2
]

代入 (X^3)：

[
p(X^3)=p_0+p_1X^3+p_2X^6
]

由于 CKKS 的多项式长度固定，超过范围的指数会按照底层规则折回。

最终效果是：

> 多项式中的数据按照一种确定的规则重新排列。

这种变换叫作：

> **automorphism，自同构。**

这里不需要学习抽象代数定义。

项目上可以理解成：

> 一个保持多项式加法和乘法关系的特殊置换。

---

# 5. Automorphism 为什么能变成 slot Rotation

CKKS 编码并不是随意把 slot 塞进多项式。

它特意设计了 slot 与多项式之间的映射，使某些：

[
X\rightarrow X^k
]

形式的 automorphism，在 slot 视角下表现为：

```text
循环旋转
```

例如某个 automorphism 对应：

```text
[x0, x1, x2, x3]
        ↓
[x1, x2, x3, x0]
```

另一个 automorphism 可能对应：

```text
[x0, x1, x2, x3]
        ↓
[x2, x3, x0, x1]
```

OpenFHE 会根据用户提供的 rotation index：

```cpp
1
-1
2
-2
```

计算出对应的 automorphism 参数。

因此用户只需要说：

```cpp
EvalRotate(ct, 1)
```

而不需要自己计算 (k)。

---

# 6. Automorphism 会作用于密文的两个组件

设输入密文：

[
ct=(c_0,c_1)
]

正常解密关系是：

[
c_0+c_1s\approx m
]

其中：

* (s) 是私钥；
* (m) 是编码后的明文。

现在对密文的两个组件都应用 automorphism，记作：

[
\sigma
]

得到：

[
\widetilde c_0=\sigma(c_0)
]

[
\widetilde c_1=\sigma(c_1)
]

明文也会相应变成：

[
\sigma(m)
]

在 slot 层，(\sigma(m)) 就是旋转后的向量。

---

# 7. 但是私钥也被一起改变了

原来的关系是：

[
c_0+c_1s\approx m
]

对整个等式应用 (\sigma)：

[
\sigma(c_0+c_1s)\approx\sigma(m)
]

因为 automorphism 保持加法和乘法关系，所以：

[
\sigma(c_0)+\sigma(c_1)\sigma(s)
\approx
\sigma(m)
]

也就是：

[
\widetilde c_0+\widetilde c_1\widetilde s
\approx
\sigma(m)
]

其中：

[
\widetilde s=\sigma(s)
]

注意这里的私钥变成了：

[
\widetilde s
]

而不是原来的：

[
s
]

---

# 8. 这意味着什么

对密文做完 automorphism 后：

```text
旋转后的密文
```

不能直接使用原来的私钥关系：

[
c'_0+c'_1s
]

解密。

它当前对应的是：

[
\widetilde c_0+\widetilde c_1\widetilde s
]

所以 automorphism 产生了一个副作用：

```text
明文 slot 被正确旋转
        │
        ▼
但密文从私钥 s
变成了私钥 σ(s)
```

因此还需要执行：

> 从 (\sigma(s)) 切换回 (s) 的 key switching。

---

# 9. Rotation Key 是什么

为了完成这个切换，需要提前生成：

> **rotation key，旋转评估密钥。**

概念上，它帮助服务器完成：

```text
使用 σ(s) 解密的密文
          │
          ▼
使用 s 解密的密文
```

服务器不会得到：

```text
s
```

也不会得到：

```text
σ(s)
```

它只得到一份专用于这种切换的评估密钥。

---

# 10. Rotation Key 和乘法评估密钥的关系

上一段重线性化中，需要转换：

[
s^2\rightarrow s
]

使用的是：

```text
乘法评估密钥
```

Rotation 中需要转换：

[
\sigma(s)\rightarrow s
]

使用的是：

```text
旋转评估密钥
```

两者都属于 key switching：

```text
重线性化：

旧秘密关系 s²
      ↓
新秘密关系 s


Rotation：

旧秘密关系 σ(s)
      ↓
新秘密关系 s
```

所以底层算法非常相似：

```text
分解
→ ModUp
→ 与评估密钥乘加
→ ModDown
→ 得到二组件密文
```

区别主要是评估密钥中编码的“旧秘密关系”不同。

---

# 11. Rotation Key 的简化关系

假设 automorphism 后使用的新秘密是：

[
s'=\sigma(s)
]

rotation key 可以概念性地写成多组：

[
(k_{0,j},k_{1,j})
]

使得：

[
k_{0,j}+k_{1,j}s
\approx
G_js'
]

其中：

[
G_j
]

是分解权重。

这意味着每一组 rotation key 都近似表示：

```text
使用原私钥 s
加密了某一份加权后的新秘密 s'
```

然后把 automorphism 后的密文组件：

[
\widetilde c_1
]

进行分解：

[
\widetilde c_1
==============

\sum_jd_jG_j
]

分别乘 rotation key 并累加：

[
u_0=\sum_jd_jk_{0,j}
]

[
u_1=\sum_jd_jk_{1,j}
]

它们满足：

[
u_0+u_1s
\approx
\widetilde c_1s'
]

最后输出：

[
c'_0=\widetilde c_0+u_0
]

[
c'_1=u_1
]

于是：

[
c'_0+c'_1s
\approx
\widetilde c_0+\widetilde c_1s'
]

而右边就是旋转后的明文：

[
\sigma(m)
]

---

# 12. Rotation 的完整算法流程

输入：

[
ct=(c_0,c_1)
]

以及 rotation index：

[
r
]

第一步，OpenFHE 将 (r) 转换成对应的 automorphism index：

[
k
]

第二步，对密文执行 automorphism：

[
\widetilde c_0=\sigma_k(c_0)
]

[
\widetilde c_1=\sigma_k(c_1)
]

第三步，分解：

[
\widetilde c_1
]

第四步，使用 rotation evaluation key 做 key switching：

[
\sigma_k(s)\rightarrow s
]

第五步，得到新密文：

[
ct'=(c'_0,c'_1)
]

满足：

[
c'_0+c'_1s
\approx
\sigma_k(m)
]

在 slot 视角中：

[
\sigma_k(m)=\operatorname{Rotate}(m,r)
]

OpenFHE 的接口说明将一般 automorphism 描述为三个主要阶段：应用 automorphism、分解变换后的数据、执行 key switching。([GitHub][1])

---

# 13. 用数据流图表示

```text
输入 ciphertext
├── c0
└── c1
        │
        ▼
根据 rotation index
查找 automorphism 参数 k
        │
        ▼
对 c0、c1 做 automorphism
        │
        ├── c0_tilde
        └── c1_tilde
                  │
                  ▼
            分解 c1_tilde
                  │
                  ▼
                ModUp
                  │
                  ▼
        与 rotation key 乘加
                  │
                  ▼
                ModDown
                  │
                  ▼
              得到 u0、u1
                  │
          ┌───────┴────────┐
          ▼                ▼
c0_tilde + u0             u1
          │                │
          ▼                ▼
         c0'              c1'
```

最终：

```text
输出 ciphertext
├── c0'
└── c1'
```

---

# 14. OpenFHE 中为什么要提前生成 Rotation Key

使用 rotation 前，需要告诉 OpenFHE：

```text
未来会用哪些旋转距离
```

例如：

```cpp
cc->EvalRotateKeyGen(
    keyPair.secretKey,
    {1, -1, 2, -2}
);
```

这会为对应的旋转索引生成评估密钥。

之后才能执行：

```cpp
auto ct1 = cc->EvalRotate(ct, 1);
auto ct2 = cc->EvalRotate(ct, -2);
```

OpenFHE 的 `EvalRotateKeyGen()` 内部调用 automorphism-key generation，并按索引保存相应的评估密钥。([GitHub][1])

---

# 15. 为什么每个 Rotation Index 通常需要不同的 Key

向左旋转 1 对应：

[
\sigma_{k_1}(s)
]

向左旋转 2 对应：

[
\sigma_{k_2}(s)
]

向右旋转 1 又对应另一个：

[
\sigma_{k_3}(s)
]

不同 automorphism 会产生不同的新秘密关系。

所以通常需要不同的切换密钥：

```text
rotate +1 key
rotate +2 key
rotate -1 key
...
```

这意味着：

> 支持的旋转距离越多，rotation key 总存储量通常越大。

---

# 16. 能不能只生成少量 Rotation Key

可以使用组合方式。

例如只生成：

```text
+1
+2
+4
+8
```

如果要旋转：

[
7
]

可以组合：

[
7=4+2+1
]

执行：

```text
Rotate 4
→ Rotate 2
→ Rotate 1
```

这样可以减少 key 数量。

但代价是：

```text
一次目标 rotation
变成多次 automorphism + key switching
```

所以存在权衡：

```text
生成更多 rotation keys
→ 存储更大
→ 单次 rotation 更快

生成较少 rotation keys
→ 存储较小
→ 组合 rotation 更慢
```

对于 RVV 加速器，这是非常重要的系统设计选项。

---

# 17. Rotation 会消耗 Level 吗

Rotation 本身没有密文乘法。

因此它不会让 scale 从：

[
\Delta
]

变成：

[
\Delta^2
]

通常也不需要 rescale。

所以一般来说：

```text
组件数量：
2 → 2

scale：
基本不变

tower 数量：
基本不变

level：
基本不变
```

但是 rotation 内部包含 key switching，所以会增加一些误差，并产生较大的计算和密钥读取开销。

---

# 18. Rotation 的 slot 范围

Rotation 是在配置的 slot/batch 范围内循环进行的。

如果物理容量比实际输入向量更大，而且没有把 batch size 配置为较小范围，那么补零位置也会参与循环旋转。

例如物理 slot 范围是 8：

```text
[1, 2, 3, 4, 0, 0, 0, 0]
```

向左旋转 2：

```text
[3, 4, 0, 0, 0, 0, 1, 2]
```

而不会自动只在前四个非零元素中循环。

只有当逻辑 batch size 配置为 4 时，才会表现为：

```text
[1, 2, 3, 4]
      ↓ Rotate 2
[3, 4, 1, 2]
```

OpenFHE 的 CKKS 示例特别提醒，rotation 的循环范围由配置的 batch size 决定；未设置时会使用完整的可用打包范围。([GitHub][2])

---

# 19. Automorphism 在 DCRTPoly 中怎样执行

回到硬件数据。

输入：

```text
c0[component 0][tower][index]
c1[component 1][tower][index]
```

automorphism 不会把不同 tower 混在一起。

对于每个 tower：

```text
q0 tower 独立置换
q1 tower 独立置换
q2 tower 独立置换
...
```

所以：

```cpp
for each tower:
    automorphism_permute(c0[tower])
    automorphism_permute(c1[tower])
```

每个 tower 使用相同的逻辑 automorphism，但数组内容和模数不同。

---

# 20. 在 NTT 形式下，Automorphism 主要是什么

密文通常处于：

```text
EVALUATION / NTT format
```

这时 automorphism 主要表现为：

> NTT 数组位置的特定置换。

可以概念性地写成：

```cpp
output[j] = input[perm_k[j]];
```

其中：

```text
perm_k
```

是由 automorphism 参数 (k) 决定的置换表。

重要的是：

```text
它通常不是简单的：

output[j] = input[j + rotation]
```

slot 旋转 1，不代表 NTT 数组也循环移动 1。

它可能对应一种更复杂的索引映射。

---

# 21. Rotation 的成本由什么组成

Rotation 可以拆成两部分。

## 第一部分：Automorphism

主要工作：

```text
读入数据
→ 索引置换
→ 写出数据
```

算术量不大，但可能产生：

* 非连续访问；
* gather/scatter；
* SRAM bank conflict；
* 地址生成开销。

---

## 第二部分：Key Switching

主要工作：

```text
分解
→ ModUp
→ 评估密钥 MAC
→ ModDown
```

这部分通常更昂贵，因为它需要：

* 大量模乘和模加；
* NTT/INTT；
* 跨 tower 的 RNS 转换；
* 读取体积很大的 rotation key。

因此从总体性能看：

> Rotation 经常主要受 key switching 和 evaluation-key 带宽限制，而不是受单纯的索引置换限制。

---

# 22. RVV 基线映射：Automorphism

前面建议的向量映射是：

```text
一个 RVV vector
=
同一个 tower 中连续的 NTT index
```

例如：

```text
v0 =
[index 0, index 1, index 2, ..., index VL-1]
```

但 automorphism 后，输出可能需要：

```text
input[7]
input[3]
input[15]
input[11]
...
```

也就是非连续数据。

现有 RVV 可以考虑三种实现。

---

## 方法一：Indexed Load

根据预先计算的索引向量：

```text
indexVec =
[perm[j], perm[j+1], ...]
```

执行 indexed load：

```text
vector = gather(input, indexVec)
```

优点：

```text
软件简单
不需要额外重排指令
```

缺点：

```text
内存访问不连续
cache 和 SRAM 效率可能差
```

---

## 方法二：加载连续块后使用 `vrgather`

先把一块连续数据加载到多个向量寄存器：

```text
v0, v1, v2, ...
```

然后使用：

```text
vrgather
```

在寄存器内部或寄存器组间重排。

优点：

```text
内存访问连续
```

缺点：

```text
寄存器压力较大
跨 vector 重排复杂
```

---

## 方法三：专用地址生成单元

硬件根据：

```text
N
automorphism index k
当前输出 index
```

实时计算：

```text
source index
```

RVV load/store 单元按照该地址流读取。

优点：

```text
不需要存完整 permutation table
```

缺点：

```text
需要扩展地址生成逻辑
```

对于大 (N)，这种方式可能比存储完整置换表更合适。

---

# 23. 不要急着设计“一条 Rotate 指令”

从软件语义看，可以想象：

```text
vckksrotate ct, index
```

一条指令完成整个 Rotation。

但完整 rotation 需要读取：

* 两个密文多项式；
* 多个 tower；
* rotation evaluation key；
* QP 基转换常量；
* 大量中间数据。

它不是普通的一拍或几拍向量指令。

所以更合理的设计可能是：

```text
RVV 基础向量指令
+
少量模算术扩展
+
key-switching 微程序或协处理命令
```

而不是把整个 Rotation 塞进单条同步 RVV 指令。

---

# 24. 更值得融合的地方

一个朴素实现可能是：

```text
Automorphism
→ 写回内存
→ 重新读取
→ Key Switching
```

这会产生额外的数据流量。

更好的方式是：

```text
读取原始 ciphertext
        │
        ▼
按 automorphism 地址读取/置换
        │
        ▼
直接进入 key-switch decomposition
```

也就是：

> 不物化完整的中间旋转密文。

数据流：

```text
input c1
   │
   ▼ automorphism address mapping
rotated c1 stream
   │
   ▼ decomposition / ModUp
key switching
```

这样可以少一次完整 DCRTPoly 的写回和重读。

对于 RVV 实现，这可能需要：

* 置换感知的 vector load；
* key-switch kernel 接受非连续输入；
* 软件提前生成索引；
* 或硬件 automorphism 地址生成器。

---

# 25. 多个 Rotation 为什么适合 Hoisting

很多算法会对同一个密文执行：

```text
Rotate(ct, 1)
Rotate(ct, 2)
Rotate(ct, 4)
Rotate(ct, 8)
```

普通做法每次都重复：

```text
分解
ModUp
key switching
```

但 key switching 的部分预处理只依赖输入密文，不完全依赖 rotation index。

因此可以：

```text
对原密文只做一次分解和 ModUp
            │
            ├── rotation 1
            ├── rotation 2
            ├── rotation 4
            └── rotation 8
```

这叫：

> **hoisting，提升或公共预计算复用。**

OpenFHE 提供 `EvalFastRotationPrecompute()` 和 `EvalFastRotation()`，用于复用原密文的 digit decomposition；其接口说明明确指出，这种预计算可在同一个密文的多个 rotation index 之间复用。([GitHub][1])

Hoisting 后面会单独展开。

---

# 26. Rotation 对 RVV 扩展的直接启示

Rotation 可以分解成：

```text
A. 索引置换
B. Hybrid Key Switching
```

因此你的 RVV 扩展重点可能不是“slot rotate”本身，而是：

### 模算术

```text
vector modular multiply
vector modular multiply-accumulate
conditional modular add/sub
```

### Key-switch 数据路径

```text
digit decomposition
ModUp
evaluation-key MAC
ModDown
```

### 置换数据供给

```text
indexed load
gather
automorphism address generation
```

### 融合和复用

```text
automorphism + decomposition fusion
hoisted rotations
```

---

# 27. 本段必须留下的结论

## 结论一

Rotation 的 slot 效果是：

```text
[x0, x1, x2, x3]
        ↓
[x1, x2, x3, x0]
```

但底层不是简单移动密文数组。

## 结论二

CKKS 使用多项式 automorphism：

[
X\rightarrow X^k
]

实现 slot 排列变化。

## 结论三

应用 automorphism 后，密文对应的秘密关系从：

[
s
]

变成：

[
\sigma_k(s)
]

所以必须做 key switching：

[
\sigma_k(s)\rightarrow s
]

## 结论四

Rotation 通常不会改变：

```text
scale
level
tower 数量
密文组件数量
```

但会引入 key-switching 误差和较高计算成本。

## 结论五

对 RVV 而言，Rotation 包含两个不同难点：

```text
不规则索引置换
+
高成本 Hybrid Key Switching
```

其中 key switching 通常是主要开销。

## 结论六

多个 rotation 作用于同一个密文时，可以使用 hoisting 复用分解和 ModUp。

---

下一段进入：

> **一般 Key Switching：不局限于重线性化和 Rotation，统一解释“旧秘密关系 → 新秘密关系”的完整算法。**

这一段会为后面的 OpenFHE HYBRID Key Switching 精确数据流做最后铺垫。

[1]: https://github.com/openfheorg/openfhe-development/blob/main/src/pke/include/cryptocontext.h?utm_source=chatgpt.com "openfhe-development/src/pke/include/cryptocontext.h at main · openfheorg/openfhe-development · GitHub"
[2]: https://github.com/openfheorg/openfhe-development/blob/main/src/pke/examples/simple-real-numbers.cpp?utm_source=chatgpt.com "openfhe-development/src/pke/examples/simple-real-numbers.cpp at main · openfheorg/openfhe-development · GitHub"



# 第 14 段：一般 Key Switching——统一理解重线性化与 Rotation

前面已经遇到两次密钥切换。

重线性化：

[
s^2\longrightarrow s
]

Rotation：

[
\sigma(s)\longrightarrow s
]

它们看起来不同，但底层做的是同一件事：

> 把一个依赖“旧秘密”的密文，转换成依赖“新秘密”的密文，同时保持明文基本不变。

这一过程叫：

> **Key Switching，密钥切换。**

---

# 1. Key Switching 不是更换用户保存的私钥

“密钥切换”这个名字容易让人误解。

它不是：

```text
删除旧私钥
→ 创建一个新私钥
```

它实际做的是：

```text
一个使用旧秘密关系解密的密文
              │
              ▼
转换密文表示
              │
              ▼
得到一个使用新秘密关系解密的密文
```

私钥本身并不会在服务器中出现。

服务器只拿到一份专用的：

> **Key-switching evaluation key，密钥切换评估密钥。**

---

# 2. 输入密文是什么

假设输入密文为：

[
ct_{\text{old}}=(c_0,c_1)
]

它需要使用旧私钥：

[
s_{\text{old}}
]

解密。

也就是说：

[
c_0+c_1s_{\text{old}}\approx m
]

其中：

[
m
]

是密文中保存的明文信息。

现在希望输出一个新密文：

[
ct_{\text{new}}=(d_0,d_1)
]

使用新私钥：

[
s_{\text{new}}
]

解密：

[
d_0+d_1s_{\text{new}}\approx m
]

---

# 3. Key Switching 的目标公式

输入满足：

[
c_0+c_1s_{\text{old}}\approx m
]

输出希望满足：

[
d_0+d_1s_{\text{new}}\approx m
]

所以必须让：

[
d_0+d_1s_{\text{new}}
\approx
c_0+c_1s_{\text{old}}
]

观察右侧：

[
c_0+c_1s_{\text{old}}
]

其中：

[
c_0
]

不依赖任何私钥，可以直接保留。

真正需要转换的是：

[
c_1s_{\text{old}}
]

所以 Key Switching 的核心问题是：

> 怎样在不知道 (s_{\text{old}}) 和 (s_{\text{new}}) 的情况下，把 (c_1s_{\text{old}}) 转换成只包含 (s_{\text{new}}) 的形式。

---

# 4. 最简单的理想评估密钥

先假设评估密钥是一对多项式：

[
(k_0,k_1)
]

并且满足：

[
k_0+k_1s_{\text{new}}
\approx
s_{\text{old}}
]

可以把它理解为：

> 使用新私钥 (s_{\text{new}})，加密了旧私钥 (s_{\text{old}})。

现在把这对评估密钥乘以：

[
c_1
]

得到：

[
(c_1k_0,\ c_1k_1)
]

使用新私钥解密：

[
c_1k_0+c_1k_1s_{\text{new}}
]

提取 (c_1)：

# [

c_1(k_0+k_1s_{\text{new}})
]

由于：

[
k_0+k_1s_{\text{new}}
\approx s_{\text{old}}
]

所以：

[
c_1k_0+c_1k_1s_{\text{new}}
\approx
c_1s_{\text{old}}
]

最终令：

[
d_0=c_0+c_1k_0
]

[
d_1=c_1k_1
]

那么：

[
d_0+d_1s_{\text{new}}
\approx
c_0+c_1s_{\text{old}}
]

转换成功。

---

# 5. 为什么不能直接这样做

问题出在：

[
c_1
]

通常是一个非常大的模多项式。

直接计算：

[
c_1k_0,\qquad c_1k_1
]

会导致：

* 中间数值和噪声难以控制；
* 评估密钥参数非常大；
* 计算误差增加；
* 密钥切换成本过高。

因此，真实算法会先把：

[
c_1
]

拆成若干较小的部分。

---

# 6. 什么叫分解

先用普通十进制数字举例。

假设：

[
c_1=537
]

可以写成：

[
537=7\times1+3\times10+5\times100
]

定义三个权重：

[
G_0=1,\qquad G_1=10,\qquad G_2=100
]

以及三个较小数字：

[
d_0=7,\qquad d_1=3,\qquad d_2=5
]

于是：

[
c_1=\sum_jd_jG_j
]

真实 CKKS 不会使用十进制拆分，但思想相同：

```text
一个大多项式
      │
      ▼
分解成多个较小多项式
      │
      ├── digit 0
      ├── digit 1
      ├── digit 2
      └── ...
```

这些小部分通常称为：

> **digits，分解数字或分解块。**

这里的 digit 不是十进制数字，只是算法中的分解单元。

---

# 7. 评估密钥也必须对应这些分解块

如果：

[
c_1=\sum_jd_jG_j
]

那么评估密钥需要包含多对多项式：

[
(k_{0,j},k_{1,j})
]

第 (j) 对满足：

[
k_{0,j}+k_{1,j}s_{\text{new}}
\approx
G_js_{\text{old}}
]

所以：

```text
Evaluation Key
├── 第 0 对：加密 G0·s_old
├── 第 1 对：加密 G1·s_old
├── 第 2 对：加密 G2·s_old
└── ...
```

所有这些加密，都是在新秘密：

[
s_{\text{new}}
]

之下生成的。

---

# 8. 一般 Key Switching 的核心计算

首先分解：

[
c_1=\sum_jd_jG_j
]

然后分别计算：

[
u_0=\sum_jd_jk_{0,j}
]

[
u_1=\sum_jd_jk_{1,j}
]

检查：

[
u_0+u_1s_{\text{new}}
]

代入：

# [

\sum_jd_jk_{0,j}
+
\sum_jd_jk_{1,j}s_{\text{new}}
]

合并：

# [

\sum_jd_j
\left(
k_{0,j}+k_{1,j}s_{\text{new}}
\right)
]

评估密钥满足：

[
k_{0,j}+k_{1,j}s_{\text{new}}
\approx
G_js_{\text{old}}
]

因此：

[
u_0+u_1s_{\text{new}}
\approx
\sum_jd_jG_js_{\text{old}}
]

又因为：

[
\sum_jd_jG_j=c_1
]

所以：

[
u_0+u_1s_{\text{new}}
\approx
c_1s_{\text{old}}
]

最终输出：

[
d_0=c_0+u_0
]

[
d_1=u_1
]

于是：

[
d_0+d_1s_{\text{new}}
\approx
c_0+c_1s_{\text{old}}
]

---

# 9. 完整数据流

输入：

```text
Ciphertext under s_old
├── c0
└── c1
```

处理：

```text
c1
 │
 ▼
分解
 │
 ├── digit 0
 ├── digit 1
 ├── digit 2
 └── ...
```

每个 digit 与对应评估密钥相乘：

```text
digit 0 × (k0,0, k1,0)
digit 1 × (k0,1, k1,1)
digit 2 × (k0,2, k1,2)
...
```

分别累加：

```text
u0 = Σ digit_j × k0,j

u1 = Σ digit_j × k1,j
```

最后：

```text
d0 = c0 + u0
d1 = u1
```

输出：

```text
Ciphertext under s_new
├── d0
└── d1
```

---

# 10. Key-switching key 是怎样生成的

密钥生成方知道：

[
s_{\text{old}}
]

和：

[
s_{\text{new}}
]

对于每个分解权重 (G_j)，随机生成：

[
a_j
]

和小噪声：

[
e_j
]

然后计算：

[
b_j
===

## G_js_{\text{old}}

a_js_{\text{new}}
+
e_j
]

设置：

[
k_{0,j}=b_j
]

[
k_{1,j}=a_j
]

检查：

[
k_{0,j}+k_{1,j}s_{\text{new}}
]

代入：

# [

G_js_{\text{old}}
-a_js_{\text{new}}
+e_j
+a_js_{\text{new}}
]

中间两项抵消：

# [

G_js_{\text{old}}+e_j
]

所以：

[
k_{0,j}+k_{1,j}s_{\text{new}}
\approx
G_js_{\text{old}}
]

这就是评估密钥需要的关系。

---

# 11. Key Switching 为什么不能解密密文

服务器虽然拿到评估密钥，但每一对评估密钥都含有随机噪声。

服务器看到的是：

[
b_j
===

## G_js_{\text{old}}

a_js_{\text{new}}
+
e_j
]

它不知道：

* (s_{\text{old}})；
* (s_{\text{new}})；
* 具体噪声 (e_j)。

评估密钥只允许服务器完成一种预定转换：

```text
s_old 关系
    ↓
s_new 关系
```

它不是普通解密密钥。

---

# 12. 重线性化如何放进这个统一框架

原始密文乘法结果为：

[
(d_0,d_1,d_2)
]

解密式：

[
d_0+d_1s+d_2s^2
]

其中需要转换的是：

[
d_2s^2
]

把一般 Key Switching 中的变量替换为：

[
s_{\text{old}}=s^2
]

[
s_{\text{new}}=s
]

[
c_1=d_2
]

Key Switching 产生：

[
u_0+u_1s
\approx
d_2s^2
]

然后：

[
c'_0=d_0+u_0
]

[
c'_1=d_1+u_1
]

注意这里和普通二组件 Key Switching 略有不同：

普通二组件切换：

[
d_0=c_0+u_0,\qquad d_1=u_1
]

重线性化中原来已经有：

[
d_1s
]

所以要把原来的 (d_1) 加回来：

[
c'_1=d_1+u_1
]

---

# 13. Rotation 如何放进这个统一框架

输入密文：

[
(c_0,c_1)
]

应用 automorphism 后：

[
(\sigma(c_0),\sigma(c_1))
]

此时使用的秘密关系变成：

[
\sigma(s)
]

因此设置：

[
s_{\text{old}}=\sigma(s)
]

[
s_{\text{new}}=s
]

需要切换的多项式是：

[
\sigma(c_1)
]

Key Switching 产生：

[
u_0+u_1s
\approx
\sigma(c_1)\sigma(s)
]

最终：

[
c'_0=\sigma(c_0)+u_0
]

[
c'_1=u_1
]

因此 Rotation 也是标准的 Key Switching。

---

# 14. 三种情况统一对照

| 操作               |            旧秘密关系 |            新秘密关系 |       被分解的多项式 |
| ---------------- | ---------------: | ---------------: | ------------: |
| 普通 Key Switching | (s_{\text{old}}) | (s_{\text{new}}) |         (c_1) |
| 重线性化             |            (s^2) |              (s) |         (d_2) |
| Rotation         |      (\sigma(s)) |              (s) | (\sigma(c_1)) |

所以底层都可以复用同一个 Key Switching 内核。

不同点主要在于：

* 输入多项式来自哪里；
* 使用哪一套 evaluation key；
* 最后怎样合并输出组件。

---

# 15. Key Switching 通常不改变 scale

Key Switching 不进行明文乘法。

因此通常不会让：

[
\Delta\rightarrow\Delta^2
]

所以：

```text
输入 scale ≈ Δ
输出 scale ≈ Δ
```

一般也不会直接消耗普通 CKKS level。

但是它会：

* 加入新的评估密钥噪声；
* 使用大量中间模数；
* 增加计算和内存流量。

在 OpenFHE HYBRID Key Switching 内部会临时使用辅助模数 (P)，但最终仍然回到原来的 (Q) 层级。

---

# 16. 为什么 Key Switching 是 CKKS 加速器的核心

表面上看，CKKS 的核心似乎是密文乘法。

但原始密文乘法只是：

```text
4 次逐点多项式乘法
+
1 次加法
```

Key Switching 则包含：

```text
输入分解
→ RNS 基扩展
→ 多个 evaluation-key 乘法
→ 大量向量 MAC
→ RNS 基缩减
→ 输出合并
```

而且 evaluation key 通常比普通密文大很多。

因此完整 `EvalMult` 中：

```text
Raw multiplication
+
Relinearization
```

后者经常占据更大的：

* 指令数；
* 内存流量；
* 执行周期；
* 外部带宽。

Rotation 更是几乎直接由：

```text
Automorphism
+
Key Switching
```

构成。

---

# 17. 从硬件角度看 Key Switching 的三个阶段

暂时把完整流程分成三块。

## 阶段 A：分解和 ModUp

输入：

```text
Q-space DCRTPoly
```

输出多个：

```text
QP-space digit
```

这里需要：

* INTT；
* tower 分组；
* RNS 基转换；
* NTT。

---

## 阶段 B：Evaluation-key MAC

对于每个 digit：

```text
digit × key0
digit × key1
```

然后累加：

```text
acc0 += digit × key0
acc1 += digit × key1
```

这是最规则、最适合 RVV 的部分。

---

## 阶段 C：ModDown

将：

```text
QP-space acc0、acc1
```

转换回：

```text
Q-space u0、u1
```

这里又涉及：

* INTT；
* 跨 tower 的基转换；
* NTT；
* 舍入修正。

---

# 18. RVV 最自然的向量映射

仍然使用前面的映射：

```text
一个 RVV vector
=
同一个 tower 中连续的 NTT index
```

在 evaluation-key MAC 阶段：

```cpp
for each digit:
    for each QP tower:
        for index in vector chunks:
            acc0 += digit * key0
            acc1 += digit * key1
```

向量级表达：

```text
vDigit = vector load digit
vKey0  = vector load key0
vKey1  = vector load key1

vAcc0 = modular_MAC(vAcc0, vDigit, vKey0)
vAcc1 = modular_MAC(vAcc1, vDigit, vKey1)
```

因为同一个 tower 内所有 lane 共用：

[
q_i
]

所以可以共享：

* 模数；
* Barrett 常数；
* Montgomery 常数；
* Shoup 常数。

---

# 19. 现有 RVV 可以完成什么

普通 RVV 可以完成：

* 向量加载与存储；
* 向量整数加减；
* 低位乘法；
* widening multiply；
* mask 和比较；
* reduction；
* gather/slide。

但 CKKS 需要频繁计算：

[
a b\bmod q
]

其中：

* (a,b,q) 常为接近 60 位的整数；
* 中间乘积可能接近 120 位；
* 最终需要高吞吐模约减。

标准 RVV 缺少直接的：

```text
64-bit × 64-bit
→ 128-bit
→ modular reduction
```

融合操作。

所以仅使用普通 RVV，往往需要较长的指令序列。

---

# 20. 最值得考虑的自定义指令

## 向量模乘

概念语义：

```text
vd[i] = vs1[i] × vs2[i] mod q
```

例如命名：

```text
vmodmul.vv
```

模数 (q) 可以来自：

* 标量寄存器；
* 专用模数配置寄存器；
* 每个 lane 的向量寄存器。

对于 tower 内向量化，通常所有 lane 共用同一个 (q)，所以标量或配置寄存器更合适。

---

## 向量模乘累加

Key Switching 的核心是：

[
acc\leftarrow acc+a b\pmod q
]

可以设计：

```text
vmodmac.vv
```

语义：

```text
vd[i] =
vd[i] + vs1[i] × vs2[i] mod q
```

这可能比单独的：

```text
multiply
→ reduce
→ add
→ conditional reduce
```

显著减少指令和寄存器流量。

---

## 向量模乘双输出

每个 digit 同时要乘：

```text
key0
key1
```

可以考虑更激进的融合：

```text
acc0 += digit × key0
acc1 += digit × key1
```

不过一条指令写两个向量目标寄存器，会增加 ISA 和微架构复杂度。

第一版可以先保持单输出指令。

---

# 21. Evaluation-key 数据访问模式

假设有：

[
D
]

个分解 digit，以及：

[
L_{QP}
]

个 (QP) tower。

每个 digit 对应两份 key：

```text
key0[digit][tower][index]
key1[digit][tower][index]
```

访问模式大致是：

```text
for digit
    for tower
        stream digit polynomial
        stream key0 polynomial
        stream key1 polynomial
        update acc0 and acc1
```

这里 evaluation key 是主要输入流。

每处理一个元素，至少可能读取：

```text
1 个 digit 元素
1 个 key0 元素
1 个 key1 元素
```

还要读写或保留：

```text
acc0
acc1
```

所以这是一个强烈依赖内存带宽的 kernel。

---

# 22. 为什么累加器最好留在向量寄存器中

朴素做法：

```text
每处理一个 digit
→ 读取 acc
→ 做乘加
→ 写回 acc
```

会反复读写中间累加结果。

更好的方式：

```text
加载一个 index block 的 acc0、acc1
        │
        ▼
在向量寄存器中遍历所有 digits
        │
        ▼
只在最后写回一次
```

伪代码：

```cpp
for (tower = 0; tower < LQP; tower++) {
    for (indexBlock = 0; indexBlock < N; indexBlock += VL) {
        vAcc0 = 0;
        vAcc1 = 0;

        for (digit = 0; digit < D; digit++) {
            vDigit = load(digitData[digit][tower][indexBlock]);
            vKey0  = load(evalKey0[digit][tower][indexBlock]);
            vKey1  = load(evalKey1[digit][tower][indexBlock]);

            vAcc0 = modMac(vAcc0, vDigit, vKey0, q);
            vAcc1 = modMac(vAcc1, vDigit, vKey1, q);
        }

        store(acc0[tower][indexBlock], vAcc0);
        store(acc1[tower][indexBlock], vAcc1);
    }
}
```

这会增加对 evaluation key 的流式读取，但减少 accumulator 的内存访问。

---

# 23. 循环顺序的选择

可以采用两种主要循环顺序。

## Digit 优先

```text
for digit
    for tower
        for index
```

优点：

* 适合连续读取一组 evaluation key；
* 一个 digit 数据可能有较好局部性。

缺点：

* acc0、acc1 需要反复读取和写回；
* 除非整个累加器能留在缓存中。

---

## Tower/index block 优先

```text
for tower
    for index block
        for digit
```

优点：

* acc0、acc1 可以长期留在向量寄存器；
* 适合 `vmodmac`。

缺点：

* 每个 digit 的 key 地址不断切换；
* evaluation key 布局必须适配这种访问顺序。

对于 RVV，第二种通常更利于减少累加器流量。

但最终要结合：

* VLEN；
* 向量寄存器数量；
* cache 大小；
* evaluation key 存储布局；
* DMA 传输颗粒度。

---

# 24. Key Switching 不适合做成一条普通短指令

完整 Key Switching 会处理：

* 数十个 tower；
* 数万至数十万个 index；
* 多组 evaluation key；
* ModUp 和 ModDown；
* 大量内存数据。

所以不适合设计成类似：

```text
vkeyswitch vd, vs
```

并要求它像普通向量加法一样快速完成。

更现实的方案是分层设计：

```text
软件/OpenFHE
    │
    ▼
Key-switching kernel
    │
    ├── 普通 RVV load/store
    ├── 自定义模乘/MAC 指令
    ├── NTT kernel
    └── RNS conversion kernel
```

或者使用：

```text
长延迟协处理器命令
```

由专用状态机完成整个 Key Switching。

如果目标明确是“RVV 指令集扩展”，第一版更适合：

> 扩展通用的模算术原语，而不是直接扩展整个 Key Switching。

---

# 本段必须留下的结论

## 结论一

一般 Key Switching 的目标是：

[
c_0+c_1s_{\text{old}}
\longrightarrow
d_0+d_1s_{\text{new}}
]

同时保持明文基本不变。

## 结论二

真正需要转换的是：

[
c_1s_{\text{old}}
]

因为 (c_0) 不依赖私钥。

## 结论三

算法先把 (c_1) 分解成多个 digits，再与多组 evaluation key 进行乘加。

## 结论四

重线性化和 Rotation 都是一般 Key Switching 的特殊情况：

```text
Relinearization:
s² → s

Rotation:
σ(s) → s
```

## 结论五

Key Switching 的主要阶段是：

```text
分解与 ModUp
→ evaluation-key MAC
→ ModDown
```

## 结论六

对于 RVV，最规则、最值得加速的核心是：

```text
向量模乘
向量模乘累加
```

而 ModUp 和 ModDown 还需要解决跨 tower 数据处理。

---

下一段进入最重要的工程章节之一：

> **OpenFHE HYBRID Key Switching 的完整数据流：tower 怎样分组、什么是 digit、Q 如何扩展到 QP、evaluation-key MAC 如何执行，以及最后怎样 ModDown 回 Q。**



# 第 15 段：OpenFHE HYBRID Key Switching 完整数据流

这一段开始进入你做 CKKS 加速器最关心的部分。

前面讲的是：

> 理想化的 Key Switching。

现在进入：

> OpenFHE 里的实际工程版本。

也就是：

```text id="p9y0lq"
HYBRID Key Switching
```

它是 OpenFHE CKKS 中非常重要的一部分。

这一段会重点回答：

1. DCRTPoly 里的 tower 怎么参与 Key Switching？
2. 什么叫 digit decomposition？
3. 为什么需要辅助模数 P？
4. ModUp 做什么？
5. Evaluation key MAC 到底怎么算？
6. ModDown 为什么能回来？
7. 对 RVV 加速器意味着什么？

---

# 1. 先回忆普通 Key Switching

之前我们有：

[
c_0+c_1s_{old}
]

希望变成：

[
d_0+d_1s_{new}
]

核心：

把：

[
c_1s_{old}
]

转换成：

[
u_0+u_1s_{new}
]

算法：

```text id="y7j1qa"
c1

↓

分解

↓

digit0 digit1 digit2 ...

↓

× evaluation key

↓

累加

↓

得到 u0,u1
```

---

但是这个描述隐藏了一个问题：

> CKKS 中的 c1 不是普通整数。

它是：

```text id="3v9h0d"
DCRTPoly
```

---

# 2. 回忆 DCRTPoly 结构

一个多项式：

[
a(X)
]

在 OpenFHE 中表示：

```text id="6awq8f"
DCRTPoly

tower 0:
a mod q0

tower 1:
a mod q1

tower 2:
a mod q2

...
```

例如：

[
Q=q_0q_1q_2q_3q_4
]

那么：

```text id="i9y5w1"
c1

tower0:
[c0,c1,c2...]

tower1:
[d0,d1,d2...]

tower2:
[e0,e1,e2...]

tower3:
[f0,f1,f2...]

tower4:
[g0,g1,g2...]
```

注意：

这些 tower 共同表示同一个大整数多项式：

[
c_1 \pmod Q
]

---

# 3. 为什么不能直接按 tower 分解

一个错误想法：

```
tower0 = digit0
tower1 = digit1
tower2 = digit2
```

不对。

因为：

tower 是：

> 模数表示。

digit 是：

> 数值分解。

二者不是同一个维度。

---

举例：

一个普通整数：

[
537
]

如果模数：

[
q_0=100
]

[
q_1=101
]

那么：

tower 表示：

```text id="5f2x7n"
tower0:
537 mod 100 = 37

tower1:
537 mod 101 = 32
```

这是：

```text id="k5t8p3"
同一个数字
在不同模数下的表示
```

而 digit decomposition 是：

```text id="j8b5z2"
537

↓

5×100+3×10+7
```

完全不同。

---

# 4. OpenFHE 为什么采用 HYBRID

有两种经典 Key Switching 方法。

## 方法 A：BV（Brakerski-Vaikuntanathan）

思想：

```text
按大整数基分解
```

类似：

[
c_1=d_0B^0+d_1B^1+...
]

优点：

简单。

缺点：

evaluation key 很大。

---

## 方法 B：GHS / HYBRID

OpenFHE 常用：

> Hybrid key switching。

思想：

同时利用：

* RNS tower；
* digit decomposition。

目标：

减少：

* evaluation key 数量；
* 内存；
* key switching 时间。

---

# 5. HYBRID 的核心思想

一句话：

> 不把整个 Q 当成一个巨大整数拆，而是把 RNS tower 分组，每组作为一个 digit。

例如：

当前：

[
Q=q_0q_1q_2q_3q_4q_5
]

假设分成：

```text id="7q1g1s"
digit 0:

q0 q1


digit 1:

q2 q3


digit 2:

q4 q5
```

那么：

```text id="ym8l1z"
c1

↓

digit0
digit1
digit2
```

---

这就是 HYBRID 的：

> digit decomposition。

---

# 6. 为什么叫 Hybrid

因为它混合：

## RNS decomposition

利用：

[
Q=q_0q_1...q_L
]

天然的 tower。

---

## Gadget decomposition

利用：

[
G_0,G_1,...
]

的分解思想。

所以：

```text id="l8u7js"
Hybrid

=

RNS 分块

+

digit decomposition
```

---

# 7. 引入辅助模数 P

这是 OpenFHE HYBRID 最关键的地方。

正常密文：

[
Q
]

例如：

```text id="9x0r6y"
q0 q1 q2 q3 q4 q5
```

但是 Key Switching 中需要：

* 重新组合；
* 扩展；
* 除法；
* 舍入。

因此需要额外空间。

引入：

[
P
]

辅助模数：

[
P=p_0p_1...
]

于是计算空间：

[
QP
]

---

可以理解为：

```text id="f1t0jv"
普通密文：

Q


Key Switching 临时空间：

Q × P
```

---

# 8. 为什么需要 P

举一个直观例子。

假设：

[
x
]

只知道：

```text id="5s8u9a"
x mod q0

x mod q1

x mod q2
```

现在想做：

[
x/q_L
]

或者：

重新组织：

[
x
]

需要更大的整数空间。

P 就像：

> 临时增加的工作纸。

计算完成后：

```text id="w2l9s4"
QP

↓

Q
```

---

# 9. 完整 HYBRID Key Switching 流程

现在进入完整数据流。

输入：

```text id="x6v2r0"
cipher component:

c1

Q-space

DCRTPoly
```

目标：

生成：

```text id="7u2m8q"
u0

u1

Q-space
```

---

整体：

```text id="w8p3z1"

c1(Q)

    |
    |
    v

Digit Decomposition

    |
    |
    v

ModUp

(Q → QP)

    |
    |
    v

Evaluation Key Multiply-Accumulate

    |
    |
    v

ModDown

(QP → Q)

    |
    |
    v

u0,u1(Q)

```

---

# 10. 第一步：Digit Decomposition

假设：

[
Q=q_0q_1q_2q_3
]

分两组：

```text id="4q9j0h"
digit0:

q0,q1


digit1:

q2,q3
```

那么：

[
c_1
]

被表示为：

[
c_1=d_0+d_1G_1
]

这里：

[
d_0,d_1
]

分别对应两个 RNS 分组。

---

注意：

实际不是简单：

```text id="1z9h5v"
拿两个 tower
```

而是：

需要把分组转换成适合 key switching 的 digit 表示。

---

# 11. 第二步：ModUp

现在：

digit 还在：

[
Q
]

空间。

但是 evaluation key 在：

[
QP
]

空间。

所以需要：

[
Q\rightarrow QP
]

这个过程叫：

> Modulus Raising / ModUp。

---

举例：

原：

```text id="4x6z8a"
digit0:

q0
q1
```

扩展：

```text id="u7t5g3"
digit0:

q0
q1
p0
p1
```

---

注意：

不是重新生成数据。

而是：

利用 CRT 关系：

计算：

[
x\bmod p_i
]

---

所以：

ModUp 本质：

> 从已有 RNS 表示恢复足够信息，再计算到新的模数基。

---

# 12. ModUp 为什么贵

因为它涉及：

跨 tower 运算。

不像：

```text id="x1w8zr"
a[i] × b[i]
```

这种独立操作。

它需要：

```text id="h3y8na"
q tower

↓

p tower
```

之间通信。

因此：

* memory access 不规则；
* 数据依赖更强；
* SIMD 难度更高。

---

# 13. 第三步：Evaluation Key MAC

这是最适合 RVV 的阶段。

现在：

digit 已经在：

[
QP
]

空间。

评估密钥：

也在：

[
QP
]

空间。

执行：

[
digit_j \times EK_j
]

其中：

evaluation key：

[
(EK_{0,j},EK_{1,j})
]

计算：

[
u_0=\sum_j digit_j EK_{0,j}
]

[
u_1=\sum_j digit_j EK_{1,j}
]

---

数据流：

```text id="3e6m5j"

digit polynomial

        ×

evaluation key polynomial

        |

        v

mod multiply

        |

        v

accumulate


```

---

# 14. 这个阶段为什么适合 RVV

因为对于固定 tower：

每个 coefficient：

独立。

例如：

```text id="0w6m2r"
index:

0:
a0*b0 mod q

1:
a1*b1 mod q

2:
a2*b2 mod q

...
```

没有跨 lane 依赖。

所以：

```text id="5yd9aw"
RVV vector multiply-add
```

非常适合。

---

# 15. 第四步：ModDown

经过累加：

得到：

[
u_0^{QP}
]

[
u_1^{QP}
]

但是最终密文只能使用：

[
Q
]

所以：

[
QP\rightarrow Q
]

这个过程叫：

> Modulus Reduction / ModDown。

---

直观：

类似：

你临时在：

```text id="8c0dby"
Q×P
```

空间工作。

现在：

把 P 的影响除掉。

---

# 16. ModDown 的直觉公式

假设：

[
x_{QP}
]

包含：

[
x+P\cdot noise
]

除以：

[
P
]

并舍入：

得到：

[
x
]

---

真实 CKKS 中：

需要：

* CRT；
* 常数乘；
* 舍入；
* 模约减。

---

# 17. 最终输出

得到：

```text id="j8j4b0"

u0(Q)

u1(Q)

```

然后回到：

重线性化：

[
c'_0=d_0+u_0
]

[
c'_1=d_1+u_1
]

Rotation：

[
c'_0=\sigma(c_0)+u_0
]

[
c'_1=u_1
]

---

# 18. OpenFHE 中对应的数据结构

大致对应：

```text id="y3k7jd"

Ciphertext

 └── DCRTPoly

      ├── tower q0
      ├── tower q1
      ├── tower q2
      └── ...


EvalKey

 └── vector<DCRTPoly>

      ├── key digit0
      ├── key digit1
      ├── key digit2
      └── ...

```

---

# 19. 对 RVV 加速器最重要的数据流

完整 Key Switching：

```text id="4w7k8p"

DCRTPoly(Q)

    |
    | decomposition
    v

digit buffers

    |
    | ModUp
    v

digit(QP)

    |
    | stream evaluation key
    |
    | vector modular MAC
    v

accumulator(QP)

    |
    | ModDown
    v

output(Q)

```

---

# 20. 哪些部分最值得硬件化

按优先级：

## 第一：

### Modular MAC

因为：

* 数据规则；
* 算量最大；
* 最适合 RVV。

例如：

[
acc+=a\times b\bmod q
]

---

## 第二：

### ModUp / ModDown

原因：

* 算量大；
* 是性能瓶颈。

但是：

* 数据依赖复杂；
* 需要更多架构设计。

---

## 第三：

### Digit decomposition

相对轻一些。

但是：

* 会影响数据布局；
* 影响 evaluation key 访问。

---

# 21. 一个非常重要的硬件观点

Key Switching 的瓶颈不是单纯乘法。

它更像：

```text id="2qk6s8"

大量数据搬运

        +

大量模乘累加

        +

RNS转换

```

所以：

如果你的 RVV 扩展只提升：

[
64bit \times 64bit
]

可能收益有限。

因为可能：

```text id="0zh9bg"
计算单元已经很快

但是：

evaluation key 喂不进去
```

---

# 22. 本段必须留下的结论

## 结论一

OpenFHE HYBRID Key Switching：

核心流程：

```text
Digit decomposition

↓

ModUp (Q→QP)

↓

Evaluation key MAC

↓

ModDown (QP→Q)
```

---

## 结论二

HYBRID 的 digit 主要来自：

> RNS tower 分组。

不是简单十进制拆分。

---

## 结论三

P 是辅助模数：

用于：

* 扩展计算空间；
* 支持 key switching 中间计算。

---

## 结论四

Evaluation-key MAC 是最适合 RVV 加速的部分。

---

## 结论五

Key Switching 是 CKKS 加速器最值得优化的热点之一，因为：

* 数据量巨大；
* 调用频繁；
* 计算密集；
* 内存压力大。

---

下一段：

# 第 16 段：OpenFHE CKKS 一次 EvalMult 的完整数据流

会把前面所有模块串起来：

```text
Encode
→ Encrypt
→ NTT
→ Multiply
→ Relinearization
→ Rescale
→ Metadata update
```

并且会开始从“算法解释”进入“加速器执行图”。

这一步之后，你基本可以开始画硬件 block diagram 了。



# 第 16 段：OpenFHE CKKS 一次 `EvalMult` 的完整数据流

这一段把前面讲过的模块真正串成一条流水线：

```text
输入密文
→ 状态检查与对齐
→ 原始密文乘法
→ 重线性化
→ 视缩放策略决定何时 Rescale
→ 更新密文元数据
→ 输出密文
```

---

# 1. 用户看到的操作

假设：

```cpp
auto ctC = cc->EvalMult(ctA, ctB);
```

从 slot 层看：

```text
ctA 加密：
[a0, a1, a2, ...]

ctB 加密：
[b0, b1, b2, ...]

ctC 解密后：
[a0×b0, a1×b1, a2×b2, ...]
```

例如：

```text
ctA：
[1.2, 3.4, -0.5, 8.1]

ctB：
[2.0, 1.0, 4.0, 0.5]

结果：
[2.4, 3.4, -2.0, 4.05]
```

但在 OpenFHE 内部，它不是一次简单的向量乘法。

---

# 2. 输入密文当前是什么形状

假设两个输入都是普通二组件密文：

```text
ctA
├── a0：DCRTPoly
└── a1：DCRTPoly

ctB
├── b0：DCRTPoly
└── b1：DCRTPoly
```

每个 `DCRTPoly` 是：

```text
DCRTPoly
├── q0 tower：[N 个元素]
├── q1 tower：[N 个元素]
├── q2 tower：[N 个元素]
└── ...
```

所以可以把一个密文近似看成三维数组：

```text
ciphertext[component][tower][index]
```

例如：

```text
component 数 = 2
tower 数     = L
每个 tower 长度 = N
```

输入数据量约为：

[
2LN
]

个模整数。

---

# 3. 密文不只有数组，还有运行状态

每个密文还带有元数据：

```text
Ciphertext
├── elements
│   ├── c0
│   └── c1
│
└── metadata
    ├── level
    ├── scalingFactor
    ├── noiseScaleDeg
    ├── slots
    └── keyTag
```

OpenFHE 的密文类确实保存 `level`、`noiseScaleDeg`、`scalingFactor` 和 `slots` 等字段；加密时，这些字段会从明文复制到密文中。([OpenFHE][1])

目前把 `noiseScaleDeg` 理解为：

> 当前密文大约包含几份基础 scale。

例如：

```text
noiseScaleDeg = 1
约表示 scale 为 Δ

noiseScaleDeg = 2
约表示 scale 为 Δ²
```

它是 OpenFHE 用于自动缩放管理的计数信息，不是实际噪声数值。

---

# 4. 第零阶段：检查密钥和参数

在开始乘法前，OpenFHE 首先需要确认：

* 两个密文不是空对象；
* 来自兼容的 `CryptoContext`；
* 属于兼容的参数集；
* 使用同一组密钥；
* 已生成乘法评估密钥。

用户提前执行：

```cpp
cc->EvalMultKeyGen(keyPair.secretKey);
```

会生成用于处理 (s^2) 的重线性化密钥。调用 `EvalMult(ctA, ctB)` 时，OpenFHE 会根据密文的 `keyTag` 查找该密钥；如果没有找到，就会报错。([OpenFHE][2])

---

# 5. 第一阶段：输入的 Level 和 Scale 对齐

假设：

```text
ctA
level = 1
towers = q0 q1 q2 q3 q4
scale ≈ Δ

ctB
level = 2
towers = q0 q1 q2 q3
scale ≈ Δ
```

它们不能直接逐 tower 相乘，因为形状不同。

OpenFHE 需要先把较高模数层的输入调整下来：

```text
ctA：
q0 q1 q2 q3 q4
        │
        ▼
丢弃或缩减 q4
        │
        ▼
q0 q1 q2 q3
```

使两个输入拥有相同的 tower 集合。

---

## Scale 也要兼容

假设：

```text
ctA scale ≈ Δ

ctB scale ≈ Δ²
```

二者乘法后会产生：

[
\Delta^3
]

这未必符合当前计算图的预期。

因此自动缩放模式还可能先调整：

* `level`；
* tower 数量；
* `noiseScaleDeg`；
* 实际 `scalingFactor`。

OpenFHE 的可变输入乘法接口明确允许输入在运算中被自动 rescale 或丢弃 towers；CKKS 实现也提供了 `AdjustLevelsAndDepthInPlace()` 一类内部方法。([OpenFHE][3])

暂时把这一步统一称为：

```text
Operand Alignment
输入操作数对齐
```

---

# 6. 对齐后的输入状态

经过对齐后，假设两个密文都变成：

```text
ctA
├── 2 个组件
├── L 个 towers
├── scale ≈ Δ
└── NTT 形式

ctB
├── 2 个组件
├── L 个 towers
├── scale ≈ Δ
└── NTT 形式
```

此时才能进入真正的乘法核。

---

# 7. 第二阶段：原始密文乘法

两个密文：

[
ct_A=(a_0,a_1)
]

[
ct_B=(b_0,b_1)
]

它们的解密表达式分别是：

[
a_0+a_1s
]

和：

[
b_0+b_1s
]

相乘：

[
(a_0+a_1s)(b_0+b_1s)
]

展开后：

[
d_0+d_1s+d_2s^2
]

其中：

[
d_0=a_0b_0
]

[
d_1=a_0b_1+a_1b_0
]

[
d_2=a_1b_1
]

得到三组件临时密文：

```text
ctRaw
├── d0
├── d1
└── d2
```

---

# 8. NTT 形式下的原始乘法

因为输入通常处于 NTT 形式，所以每个多项式乘法都变成逐位置模乘。

对第 (i) 个 tower、第 (j) 个 NTT 位置：

[
d_0[i][j]
=========

a_0[i][j]b_0[i][j]\bmod q_i
]

[
d_1[i][j]
=========

a_0[i][j]b_1[i][j]
+
a_1[i][j]b_0[i][j]
\bmod q_i
]

[
d_2[i][j]
=========

a_1[i][j]b_1[i][j]\bmod q_i
]

核心伪代码：

```cpp
for (tower = 0; tower < L; tower++) {
    q = modulus[tower];

    for (index = 0; index < N; index += VL) {
        va0 = load(a0[tower][index]);
        va1 = load(a1[tower][index]);
        vb0 = load(b0[tower][index]);
        vb1 = load(b1[tower][index]);

        vd0 = modMul(va0, vb0, q);

        vd1 = modMul(va0, vb1, q);
        vd1 = modMac(vd1, va1, vb0, q);

        vd2 = modMul(va1, vb1, q);

        store(d0[tower][index], vd0);
        store(d1[tower][index], vd1);
        store(d2[tower][index], vd2);
    }
}
```

---

# 9. 原始乘法的算术量

对于：

* (L) 个 towers；
* 每个 tower 长度为 (N)；

原始乘法需要：

[
4LN
]

次模乘：

```text
a0×b0
a0×b1
a1×b0
a1×b1
```

以及：

[
LN
]

次模加：

```text
a0×b1 + a1×b0
```

如果所有中间结果都写回内存，数据流大致是：

```text
读取：
a0、a1、b0、b1
共 4LN 个元素

写出：
d0、d1、d2
共 3LN 个元素
```

这是一个非常规则的 RVV kernel。

---

# 10. 原始乘法后 Scale 发生什么

假设两个输入：

```text
ctA scale ≈ Δ
ctB scale ≈ Δ
```

乘法后：

[
\Delta_{\text{raw}}
===================

# \Delta\times\Delta

\Delta^2
]

OpenFHE 在密文乘法结果中会把两个输入的 `noiseScaleDeg` 相加，并把两个输入的 `scalingFactor` 相乘。([OpenFHE][2])

例如：

```text
输入 A：
noiseScaleDeg = 1
scale ≈ Δ

输入 B：
noiseScaleDeg = 1
scale ≈ Δ

原始输出：
noiseScaleDeg = 2
scale ≈ Δ²
```

但此时还没有解决第三个组件 (d_2)。

---

# 11. 第三阶段：重线性化

原始输出：

```text
(d0, d1, d2)
```

使用的解密表达式是：

[
d_0+d_1s+d_2s^2
]

普通 CKKS 密文希望恢复成：

```text
(c0', c1')
```

使用：

[
c'_0+c'_1s
]

解密。

所以要将：

[
d_2s^2
]

转换成：

[
u_0+u_1s
]

这就是上一章讲的重线性化。

---

# 12. 重线性化内部调用 HYBRID Key Switching

输入第三个组件：

```text
d2，位于 Q-space
```

内部数据流：

```text
d2(Q)
  │
  ▼
RNS digit decomposition
  │
  ▼
每个 digit 做 ModUp
Q → QP
  │
  ▼
与乘法评估密钥执行 MAC
  │
  ▼
得到 acc0(QP)、acc1(QP)
  │
  ▼
ModDown
QP → Q
  │
  ▼
得到 u0(Q)、u1(Q)
```

然后：

[
c'_0=d_0+u_0
]

[
c'_1=d_1+u_1
]

输出恢复为：

```text
ctRelin
├── c0'
└── c1'
```

OpenFHE 的高层二密文 `EvalMult` 会取得乘法评估密钥，并调用带评估密钥的乘法路径；`EvalMultNoRelin` 则提供不执行该重线性化的版本。([OpenFHE][2])

---

# 13. 重线性化前后的状态

重线性化前：

```text
组件数量：3
tower 数：L
scale：约 Δ²
秘密关系：1、s、s²
```

重线性化后：

```text
组件数量：2
tower 数：通常仍为 L
scale：仍约 Δ²
秘密关系：1、s
```

重线性化主要解决：

```text
组件数量和 s² 项
```

它不负责把：

[
\Delta^2
]

降低成：

[
\Delta
]

---

# 14. 第四阶段：Rescale

重线性化后仍然有：

```text
scale ≈ Δ²
```

如果立即执行 Rescale：

```text
scale：
Δ² → 约 Δ

tower 数：
L → L-1
```

Rescale 会删除一个模数层，并对剩余 towers 进行必要的缩放和舍入修正。

---

# 15. 一个必须澄清的 OpenFHE 接口细节

之前为了建立主线，我们把：

```text
EvalMult
=
原始乘法
+ 重线性化
+ Rescale
```

作为简化理解。

精确到 OpenFHE 接口，需要分清：

## `EvalMult`

```cpp
auto ctC = cc->EvalMult(ctA, ctB);
```

明确使用重线性化密钥完成同态乘法，但 Rescale 的实际时机还会受所选 `ScalingTechnique` 和自动层级管理策略影响。

## `ComposedEvalMult`

```cpp
auto ctC = cc->ComposedEvalMult(ctA, ctB);
```

OpenFHE 的接口明确将其定义为：

```text
乘法
+ 重线性化
+ Rescale
```

一次组合完成。

## `Rescale`

也可以显式调用：

```cpp
auto ctD = cc->Rescale(ctC);
```

在 CKKS 中它是 `ModReduce` 的别名。([GitHub][4])

因此，对硬件设计更准确的抽象是：

```text
EvalMult 核心：
Raw Multiply
→ Relinearization

缩放调度：
可能立即 Rescale
也可能由自动策略延后
```

---

# 16. 什么叫“延迟 Rescale”

假设第一次乘法后：

```text
scale ≈ Δ²
noiseScaleDeg = 2
```

系统不一定立即删除 tower。

它可能暂时保留这个状态：

```text
组件：2
scale：Δ²
tower：L
```

等到：

* 下一次乘法之前；
* 与另一个密文对齐时；
* 用户显式调用 `Rescale()` 时；

再进行缩放。

这通常称为：

> **lazy rescaling，延迟重新缩放。**

好处是可能减少不必要的 Rescale 次数。

代价是运行时必须更仔细跟踪：

```text
level
noiseScaleDeg
scalingFactor
tower 数
```

OpenFHE 支持多种 `ScalingTechnique`，例如手动、固定自动和灵活自动策略，不同策略会影响 rescale 与对齐的调度。([OpenFHE][5])

---

# 17. 元数据怎样变化

先考虑没有立即 Rescale 的结果。

## 乘法并重线性化后

```text
components：
2 → 3 → 2

towers：
L → L

scale：
Δ × Δ = Δ²

noiseScaleDeg：
1 + 1 = 2

level：
通常保持当前值
```

---

## 再执行一次 Rescale 后

```text
components：
2 → 2

towers：
L → L-1

scale：
Δ² → 约 Δ

noiseScaleDeg：
2 → 约 1

level：
已消耗层数增加
```

这里统一采用 OpenFHE 的元数据口径：

> `level` 表示已经消耗的层数。

所以 Rescale 后通常是：

```text
level 数值 +1
剩余 tower 数 -1
剩余乘法深度 -1
```

此前用“level 下降”描述资源减少，是站在“剩余层数”的角度。之后统一区分：

```text
OpenFHE level：
已消耗层数，数值增加

remaining levels：
剩余层数，数值减少
```

---

# 18. 一次完整 `EvalMult` 执行图

从算法模块看：

```text
ctA、ctB
   │
   ▼
参数和密钥检查
   │
   ▼
Level / Scale 对齐
   │
   ▼
Raw Multiply
   │
   ├── d0 = a0b0
   ├── d1 = a0b1 + a1b0
   └── d2 = a1b1
   │
   ▼
三组件临时密文
   │
   ▼
Relinearization
   │
   ├── 分解 d2
   ├── ModUp
   ├── Evaluation-key MAC
   ├── ModDown
   └── 加回 d0、d1
   │
   ▼
二组件乘法结果
   │
   ▼
根据 scaling policy：
立即或延迟 Rescale
   │
   ▼
更新 metadata
   │
   ▼
输出 ciphertext
```

---

# 19. 用一个具体形状跟踪

假设：

[
N=16
]

当前有：

```text
L = 5 towers

q0 q1 q2 q3 q4
```

两个输入密文都是：

```text
2 components × 5 towers × 16 indices
```

每个输入拥有：

[
2\times5\times16=160
]

个模整数元素。

---

## 原始乘法后

产生：

```text
3 components × 5 towers × 16 indices
```

总共：

[
3\times5\times16=240
]

个元素。

---

## 重线性化后

恢复为：

```text
2 components × 5 towers × 16 indices
```

总共：

[
160
]

个元素。

---

## Rescale 后

删除最后一个 tower：

```text
2 components × 4 towers × 16 indices
```

总共：

[
128
]

个元素。

所以一次乘法链中，密文逻辑形状经历：

```text
2 × 5 × 16
      │
      ▼ Raw Multiply
3 × 5 × 16
      │
      ▼ Relinearization
2 × 5 × 16
      │
      ▼ Rescale
2 × 4 × 16
```

---

# 20. 对 RVV 的算子拆分

对于 RVV-based 扩展，不建议把完整 `EvalMult` 视为一个不可分割黑盒。

更适合拆成下面几个 kernel。

## Kernel A：操作数对齐

可能包含：

```text
LevelReduce
Rescale
Scale adjustment
```

特点：

* 可能跨 tower；
* 可能需要 INTT；
* 不完全是规则 SIMD。

---

## Kernel B：Raw Multiply

```text
(a0,a1) × (b0,b1)
→ (d0,d1,d2)
```

特点：

* 完全规则；
* tower 内独立；
* index 间独立；
* 最适合 RVV。

核心指令：

```text
vmodmul
vmodmac
```

---

## Kernel C：Hybrid Relinearization

```text
d2
→ decomposition
→ ModUp
→ EK MAC
→ ModDown
→ u0,u1
```

特点：

* 算术量大；
* evaluation key 流量大；
* 同时包含规则 SIMD 和跨 tower 处理。

---

## Kernel D：输出合并

```text
c0' = d0 + u0
c1' = d1 + u1
```

特点：

* 规则向量模加；
* 容易与 Key Switching 尾部融合。

---

## Kernel E：Rescale

```text
2 components × L towers
→
2 components × (L-1) towers
```

特点：

* 跨 tower；
* 需要特殊 RNS 缩放；
* 可能包含 INTT 和 NTT。

---

# 21. 最自然的 RVV 向量映射

固定一个：

```text
component
tower
```

让 RVV lane 覆盖连续 `index`：

```text
lane 0 → index j
lane 1 → index j+1
lane 2 → index j+2
...
```

于是：

```cpp
for (component)
    for (tower)
        for (indexBlock)
            RVV operation
```

同一个向量中的所有 lane：

* 使用同一个模数 (q_i)；
* 共享同一套 Barrett 或 Montgomery 常量；
* 进行 unit-stride load/store。

这对 Raw Multiply 和 EK MAC 都很合适。

---

# 22. Raw Multiply 的 RVV 寄存器需求

处理一个向量块时，至少需要输入：

```text
va0
va1
vb0
vb1
```

输出或中间值：

```text
vd0
vd1
vd2
```

再加上：

* 模数参数；
* 模约减中间寄存器；
* mask 或进位信息。

所以 raw multiply 的寄存器压力并不小。

一种执行顺序可以是：

```text
1. vd0 = a0 × b0
2. vd1 = a0 × b1
3. vd1 += a1 × b0
4. vd2 = a1 × b1
5. 写出 d0、d1、d2
```

如果有 `vmodmac`：

```text
vd1 = modMul(a0,b1)
vd1 = modMac(vd1,a1,b0)
```

可以避免额外的模加指令和部分中间约减。

---

# 23. 哪些中间结果不应该写回 DRAM

最朴素的数据流是：

```text
Raw Multiply
→ d0、d1、d2 写入 DRAM

Relinearization
→ 从 DRAM 读取 d2
→ u0、u1 写入 DRAM

Output Merge
→ 重新读取 d0、d1、u0、u1
```

这会产生大量中间流量。

更好的结构是：

```text
Raw Multiply
├── d0 保留在 scratchpad
├── d1 保留在 scratchpad
└── d2 直接送入 Key Switching 前处理
```

Key Switching 结束后：

```text
u0 直接与 d0 相加
u1 直接与 d1 相加
```

最终只写出：

```text
c0'
c1'
```

这样可以避免：

* `d2` 的完整 DRAM 写回和重读；
* `u0/u1` 的完整中间写回；
* `d0/d1` 的重复搬运。

---

# 24. 但是不能简单逐元素立即处理 d2

这里有一个限制。

Raw Multiply 输出的 (d_2) 通常处于 NTT 形式。

HYBRID decomposition 和 ModUp 的部分步骤需要系数形式：

```text
d2 NTT
   │
   ▼
INTT
   │
   ▼
d2 coefficient
   │
   ▼
RNS decomposition / ModUp
```

所以不能只是：

```text
算出一个 d2[index]
→ 立刻做完整 Key Switching
```

因为 INTT 需要看到整个 tower 或完整的 NTT stage 数据。

更现实的融合方式是：

```text
Raw Multiply
→ d2 写入片上 NTT scratchpad
→ INTT
→ decomposition / ModUp
```

也就是避免 DRAM，而不是完全消除中间缓冲。

---

# 25. 评估密钥流量为什么可能主导性能

假设 HYBRID 分解有：

[
D
]

个 digits。

QP 空间有：

[
L_{QP}
]

个 towers。

每个 digit 对应两份评估密钥多项式：

```text
EK0[digit][tower][index]
EK1[digit][tower][index]
```

仅评估密钥读取量就近似为：

[
2DL_{QP}N
]

个模整数。

相比之下，原始乘法只读取：

[
4LN
]

个输入元素。

当：

* (D>1)；
* (L_{QP}>L)；

时，evaluation key 的读取量可能明显超过 raw multiply 的输入量。

因此完整 `EvalMult` 的瓶颈通常不是单纯的四次逐点乘法，而是：

```text
HYBRID Key Switching
+
Evaluation-key bandwidth
+
RNS conversion
```

---

# 26. 面向 RVV 的第一版指令扩展建议

从这条完整数据流看，第一版最有普适性的自定义指令仍然是：

## 向量模乘

```text
vd[i] = vs1[i] × vs2[i] mod q
```

## 向量模乘累加

```text
vd[i] =
vd[i] + vs1[i] × vs2[i] mod q
```

## 向量快速模加减

```text
vd[i] = vs1[i] ± vs2[i] mod q
```

这些指令可以同时用于：

* Raw Multiply；
* NTT butterfly；
* Evaluation-key MAC；
* Rescale；
* ModUp/ModDown；
* 普通密文加法。

相比之下，直接设计：

```text
ckks.evalmult
```

这种整算子指令，会把：

* 内存访问；
* evaluation key 地址；
* level 管理；
* 长延迟；
* 异常处理；

全部塞进一条指令，第一版实现风险很高。

---

# 本段必须留下的结论

## 结论一

一次完整的密文乘法核心路径是：

```text
输入对齐
→ Raw Multiply
→ Relinearization
→ 视策略进行 Rescale
→ Metadata Update
```

## 结论二

Raw Multiply 将：

```text
2 个组件 × 2 个组件
```

变成：

```text
3 个组件
```

需要：

[
4LN
]

次逐点模乘。

## 结论三

Relinearization 使用 HYBRID Key Switching，把：

[
d_2s^2
]

转换成：

[
u_0+u_1s
]

并恢复为两个组件。

## 结论四

重线性化不会降低 scale；Rescale 才负责：

[
\Delta^2\rightarrow\Delta
]

以及：

```text
tower 数 L → L-1
```

## 结论五

OpenFHE 中：

* `EvalMult` 明确执行使用重线性化密钥的乘法；
* Rescale 的时机与缩放策略有关；
* `ComposedEvalMult` 明确执行乘法、重线性化和 Rescale。([OpenFHE][2])

## 结论六

对 RVV 加速器而言，完整 `EvalMult` 同时包含：

```text
规则 SIMD：
Raw Multiply、EK MAC、输出加法

跨 tower：
输入对齐、ModUp、ModDown、Rescale

高带宽流：
Evaluation Key
```

下一段用一个完整计算图：

[
y=x^2+\operatorname{Rotate}(x,1)\cdot w
]

逐步跟踪每一步的：

```text
组件数量
tower 数量
level
scale
评估密钥
内存数据流
RVV kernel
```

这样可以第一次把 CKKS 算法直接转成可执行的加速器任务图。

[1]: https://openfhe-development.readthedocs.io/en/latest/api/program_listing_file_pke_include_ciphertext.h.html?utm_source=chatgpt.com "Program Listing for File ciphertext.h — OpenFHE documentation"
[2]: https://openfhe-development.readthedocs.io/en/latest/api/program_listing_file_pke_include_cryptocontext.h.html?utm_source=chatgpt.com "Program Listing for File cryptocontext.h — OpenFHE documentation"
[3]: https://openfhe-development.readthedocs.io/en/latest/api/classlbcrypto_1_1LeveledSHEBase.html?utm_source=chatgpt.com "Template Class LeveledSHEBase — OpenFHE documentation"
[4]: https://github.com/openfheorg/openfhe-development/blob/main/src/pke/include/cryptocontext.h?utm_source=chatgpt.com "openfhe-development/src/pke/include/cryptocontext.h at main · openfheorg/openfhe-development · GitHub"
[5]: https://openfhe-development.readthedocs.io/en/latest/sphinx_rsts/misc/z_migration_guide.html?utm_source=chatgpt.com "How To Migrate A User Project From Palisade To OpenFHE — OpenFHE documentation"



