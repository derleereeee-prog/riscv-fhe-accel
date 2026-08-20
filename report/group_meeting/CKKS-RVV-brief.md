已接收这份交接记录。后续将直接进入 **CKKS→RVV 性能建模与指令设计**，不再重复基础算法章节。

建议先建立一套可计算的基线参数，例如：

```text
Ring dimension N       = 2^16
有效 Q towers L        = 10
单个 q_i 位宽          = 60 bit，使用 uint64_t 存储
HYBRID digits dnum     = 3
辅助 P towers K        = 3
RVV VLEN               = 256 bit
RVV ELEN               = 64 bit
每个向量寄存器 lane 数 = VLEN / 64 = 4
```

第一阶段模型将输出：

```text
1. 数据尺寸
   tower / DCRTPoly / ciphertext / evaluation key

2. EvalMult 操作量
   Raw Multiply 模乘次数
   Relinearization 模乘与模加次数
   ModUp / ModDown 的 RNS 转换次数
   NTT / INTT 次数

3. 内存流量
   ciphertext 读写量
   twiddle table 读取量
   evaluation-key 读取量
   临时缓冲区流量

4. RVV 周期模型
   纯 RVV
   RVV + vmodmul
   RVV + vmodmul + vmodmac
   增加 NTT 辅助指令后的上限

5. 架构结论
   计算受限还是带宽受限
   evaluation key 是否需要片上缓存
   合适的 tower、digit 与 index 循环顺序
```

建模时会明确区分以下三个量，避免把抽象算法次数与实际机器指令数混淆：

```text
标量模运算次数
RVV 向量指令次数
实际乘法器吞吐周期数
```

推荐的内核循环结构暂定为：

```cpp
for (digit = 0; digit < dnum; ++digit) {
    for (tower = 0; tower < L + K; ++tower) {
        q = modulus[tower];

        for (index = 0; index < N; index += vl) {
            // 连续 index 映射到 RVV lanes
            acc0 = modmac(acc0, digit_poly, eval_key_b);
            acc1 = modmac(acc1, digit_poly, eval_key_a);
        }
    }
}
```

核心评估指标为：

```text
cycles / coefficient / tower
bytes / modular multiplication
evaluation-key reuse distance
NTT arithmetic intensity
vmodmac 相对普通 RVV 指令序列的加速比
```

下一步应以这组基线参数为起点，先完成一张 **参数与数据尺寸表**，再推导一次 `EvalMult` 和一次 HYBRID Key Switching 的精确操作量模型。


你说得对。上一版直接进入了公式和计数，但没有先把符号体系建立起来，导致数字没有上下文。

这次从最基础开始。先只完成一件事：

> **把后续性能模型中会出现的每一个参数讲清楚。**

暂时不计算完整 `EvalMult`。

---

# 一、先建立整体层次

后续模型中的参数可以分成四组：

```text
1. CKKS 环参数
2. RNS / modulus chain 参数
3. HYBRID Key Switching 参数
4. RVV 硬件参数
```

它们之间的关系是：

```text
CKKS 决定多项式有多长
    ↓
RNS 决定一个多项式有多少个 tower
    ↓
HYBRID 决定 Key Switching 如何拆分和扩展 tower
    ↓
RVV 决定每条向量指令一次处理多少个 coefficient
```

---

# 二、CKKS 环参数

## 1. (N)：Ring Dimension

### 它是什么

CKKS 中的多项式属于：

[
R_Q=\mathbb Z_Q[X]/(X^N+1)
]

这里的 (N) 是多项式的长度，也叫：

```text
ring dimension
polynomial degree
多项式环维度
```

一个多项式可以写成：

[
a(X)=a_0+a_1X+a_2X^2+\cdots+a_{N-1}X^{N-1}
]

所以它有 (N) 个系数：

```text
a[0], a[1], ..., a[N-1]
```

### 示例

取：

[
N=65536=2^{16}
]

意味着每一个多项式有 65,536 个位置。

无论是系数形式还是 NTT 形式，通常都会保存一个长度为 65,536 的数组。

### 对硬件意味着什么

(N) 决定：

* 每个 tower 的数组长度；
* 一次 NTT 的长度；
* 每个 DCRTPoly 的基础数据量；
* 一次 CKKS 操作的主要循环次数。

通常：

[
N\text{ 增加一倍}
]

会导致：

* 多项式存储增加一倍；
* 逐点运算数量增加一倍；
* NTT 成本增加到略高于两倍，因为 NTT 是 (O(N\log N))。

### 为什么先取 (N=65536)

这是一个适合做大型 CKKS 性能分析的示例值。

它不是说所有 OpenFHE 应用都一定用这个值。实际的 (N) 会由：

* 安全等级；
* 总模数位宽；
* 乘法深度；
* OpenFHE 参数生成策略

共同决定。

---

## 2. Slots：CKKS 槽数量

CKKS 可以把多个复数打包进一个明文。

对于常见的 power-of-two cyclotomic ring：

[
\text{slots}=\frac{N}{2}
]

当：

[
N=65536
]

时：

[
\text{slots}=32768
]

也就是一个 CKKS 明文理论上可以打包 32,768 个复数。

### 需要注意

后续加速器真正处理的数组长度仍然是：

[
N=65536
]

而不是 slot 数 32,768。

原因是底层运算处理的是多项式或 NTT 数组，而不是用户看到的逻辑 slot。

因此：

```text
slot 数：用户层面的 SIMD 容量
N：底层硬件真实处理的数组长度
```

在硬件性能模型中，主要使用 (N)。

---

# 三、RNS 和 modulus chain 参数

## 3. (q_i)：单个 RNS 模数

CKKS 不直接使用一个非常大的整数模数进行计算。

它把大模数 (Q) 分解成多个较小的互素模数：

[
Q=q_0q_1q_2\cdots q_{L-1}
]

每个 (q_i) 通常称为：

```text
RNS prime
CRT modulus
tower modulus
```

### 它是什么意思

同一个多项式会分别模每个 (q_i) 保存。

例如有一个整数系数 (x)，不会直接保存完整的 (x\bmod Q)，而是保存：

[
x\bmod q_0
]

[
x\bmod q_1
]

[
\cdots
]

[
x\bmod q_{L-1}
]

因此，同一个多项式被表示成多个 residue 多项式。

---

## 4. Tower：一个模数下的完整多项式

一个 tower 就是：

> 一个长度为 (N) 的多项式数组，并且数组中所有元素都模同一个 (q_i)。

可以表示成：

```text
tower_i[index]
```

其中：

```text
tower_i[0]
tower_i[1]
...
tower_i[N-1]
```

全部属于：

[
\mathbb Z_{q_i}
]

### 示例

如果：

[
N=65536
]

而每个 residue 使用 64 bit，也就是 8 字节，那么一个 tower 的纯数据大小为：

[
65536\times 8
]

等于：

[
524288\text{ bytes}=512\text{ KiB}
]

所以以后看到：

```text
一个 tower = 512 KiB
```

它的意思不是某个抽象密码学对象，而是：

```text
一个模数下
一个长度为 65536 的 uint64_t 数组
```

---

## 5. (L)：当前 (Q) basis 中的 tower 数

令：

[
L=\text{当前密文拥有的 }q_i\text{ 数量}
]

例如：

[
L=10
]

表示当前大模数为：

[
Q=q_0q_1\cdots q_9
]

一个 `DCRTPoly` 中包含 10 个 tower。

它的数据形状近似是：

```text
DCRTPoly[tower][index]
DCRTPoly[10][65536]
```

### (L) 对性能有什么影响

一个 DCRTPoly 的 payload 大小是：

[
L\times N\times 8
]

所以 (L=10)、(N=65536) 时：

[
10\times65536\times8=5\text{ MiB}
]

也就是说：

```text
一个 DCRTPoly = 10 个 tower = 5 MiB
```

### 为什么后续示例先取 (L=10)

因为我们需要一个具体数字才能做性能模型。

这里的 (L=10) 只是基准场景，表示：

```text
当前 EvalMult 输入密文还有 10 个有效 Q towers
```

它不是说完整 modulus chain 永远只有 10 个 tower，也不是说每个 level 都有 10 个。

---

## 6. (b_q)：每个 (q_i) 的位宽

令：

[
b_q=\operatorname{bits}(q_i)
]

例如：

[
b_q\approx60
]

表示每个模数大约是 60-bit 素数。

### 为什么约 60 bit，却使用 64 bit 存储

因为普通 64 位处理器自然使用：

```cpp
uint64_t
```

保存 residue。

虽然有效值只有约 60 bit，但内存中仍占：

[
8\text{ bytes}
]

所以：

```text
模数数学位宽：约 60 bit
存储位宽：64 bit
```

这两个概念不能混淆。

### 为什么不直接使用 64-bit 满位宽模数

模乘时：

[
a\times b
]

两个约 60-bit 的数相乘可能产生约 120-bit 结果。

因此需要：

```text
64 × 64 → 128 bit
```

的乘法和中间累加能力。

这也是后续 RVV 自定义指令的核心需求之一。

---

## 7. (Q)：当前密文模数

[
Q=\prod_{i=0}^{L-1}q_i
]

如果：

```text
L = 10
每个 q_i ≈ 60 bit
```

那么 (Q) 的总位宽大约是：

[
10\times60=600\text{ bit}
]

但硬件不会用一个 600-bit 整数逐系数计算。

它会使用 10 个 60-bit residue：

```text
同一个系数
→ 模 q0 的 residue
→ 模 q1 的 residue
...
→ 模 q9 的 residue
```

因此 RNS 的意义是：

> 把一个大整数模运算变成多个彼此独立的小整数模运算。

这正是 tower 维度可以并行的原因。

---

## 8. DCRTPoly

OpenFHE 中，CKKS 的核心多项式类型通常是 `DCRTPoly`。

它可以近似理解为：

```text
DCRTPoly[tower][index]
```

在当前基准中：

```text
DCRTPoly[10][65536]
```

每一个 `DCRTPoly` 的 payload 为：

```text
10 towers × 512 KiB/tower
= 5 MiB
```

OpenFHE 的 `DCRTPoly` 内部确实保存了一组 tower 多项式，逐 tower 执行加法、乘法等操作。

---

## 9. Level：当前层级

CKKS 每次 Rescale 通常会去掉 modulus chain 末尾的一个或多个 tower。

例如初始密文有：

```text
q0 q1 q2 q3 q4 q5 q6 q7 q8 q9
```

执行一次单 tower Rescale 后，可能变成：

```text
q0 q1 q2 q3 q4 q5 q6 q7 q8
```

那么：

```text
L: 10 → 9
```

OpenFHE 的 level 元数据通常用于描述：

> 相对于完整 modulus chain，已经消耗或丢弃了多少层。

### 必须区别两个量

```text
L：当前实际剩余的 tower 数
level：已经走到 modulus chain 的什么位置
```

性能模型中通常最直接使用的是 (L)，因为 (L) 直接决定当前数据大小和运算数量。

---

# 四、密文结构参数

## 10. (C)：密文 component 数量

一个普通 CKKS 密文通常有两个 component：

[
(c_0,c_1)
]

因此：

[
C=2
]

数据结构近似为：

```text
ciphertext[component][tower][index]
```

在当前参数下：

```text
ciphertext[2][10][65536]
```

### 普通密文大小

一个 component 是一个 DCRTPoly：

```text
5 MiB
```

两个 component：

```text
2 × 5 MiB = 10 MiB
```

---

## 11. 为什么密文乘法后变成三个 component

两个二组件密文：

[
(c_0,c_1)
]

和：

[
(d_0,d_1)
]

相乘后得到：

[
e_0=c_0d_0
]

[
e_1=c_0d_1+c_1d_0
]

[
e_2=c_1d_1
]

结果是：

[
(e_0,e_1,e_2)
]

所以 Raw Multiply 后：

[
C=3
]

此时数据形状为：

```text
raw_result[3][L][N]
```

在 (L=10)、(N=65536) 时，payload 是：

```text
3 × 5 MiB = 15 MiB
```

随后重线性化主要处理 (e_2)，把三组件密文恢复成二组件密文。

OpenFHE 的二元密文乘法实现也确实构造这三个 component。

---

# 五、HYBRID Key Switching 参数

这是之前最容易让人迷惑的一组参数。

---

## 12. (d)：HYBRID digit 数

OpenFHE 中常见名称是：

```text
numPartQ
number of Q partitions
HYBRID digit 数
```

这里记为：

[
d
]

例如：

[
d=3
]

表示把当前的 (L) 个 (Q) towers 分成 3 组。

假设：

[
L=10
]

那么一种分法是：

```text
digit 0: q0 q1 q2 q3
digit 1: q4 q5 q6 q7
digit 2: q8 q9
```

即 tower 数为：

```text
[4, 4, 2]
```

### 为什么要分 digit

Key Switching 不直接对完整的大 (Q) 作为单一对象处理。

HYBRID 方法把 (Q) 分成若干复合 digit，每个 digit 由若干个 (q_i) 的乘积构成。

这样可以在：

* evaluation key 大小；
* basis conversion 成本；
* digit 数；
* 每个 digit 位宽

之间做权衡。

### (d) 变大有什么影响

通常：

```text
digit 数 d 变大
→ 每个 digit 包含的 Q towers 变少
→ 每个 digit 的复合位宽变小
→ 需要的 P 可能变小
```

但同时：

```text
digit 数 d 变大
→ evaluation-key 中 A/B 对的数量变多
→ MAC 次数和 key 流量增加
```

所以 (d) 不是越大越好。

---

## 13. (\alpha)：每个 digit 最多包含多少个 (Q) tower

OpenFHE 名称通常是：

```text
numPerPartQ
```

这里记为：

[
\alpha
]

其计算为：

[
\alpha=\left\lceil\frac{L}{d}\right\rceil
]

在：

[
L=10,\quad d=3
]

时：

[
\alpha=\left\lceil\frac{10}{3}\right\rceil=4
]

表示每个 digit 最多包含 4 个 tower。

于是：

```text
digit 0: 4 towers
digit 1: 4 towers
digit 2: 2 towers
```

OpenFHE 也是按照 `ceil(sizeQ / numPartQ)` 计算每个 partition 的最大 tower 数。

### (d) 和 (\alpha) 的区别

```text
d：一共分成多少个 digit
α：每个 digit 最多有多少个 tower
```

本例：

```text
d = 3
α = 4
```

---

## 14. (Q_j)：第 (j) 个复合 digit modulus

每个 digit 中的多个 (q_i) 相乘，形成一个复合模数。

例如：

[
Q_0=q_0q_1q_2q_3
]

[
Q_1=q_4q_5q_6q_7
]

[
Q_2=q_8q_9
]

如果每个 (q_i) 约 60 bit，那么：

```text
Q0 ≈ 240 bit
Q1 ≈ 240 bit
Q2 ≈ 120 bit
```

这里的 (Q_j) 不会作为一个 240-bit 单整数直接参与普通机器运算。

它表示的是一个 RNS digit 所覆盖的模数组合。

---

## 15. (p_j)：辅助模数

HYBRID Key Switching 除了使用当前的 (Q) basis，还引入一组辅助模数：

[
p_0,p_1,\ldots,p_{K-1}
]

这些辅助模数共同组成：

[
P=p_0p_1\cdots p_{K-1}
]

### 为什么需要 (P)

Key Switching 中需要进行 basis 扩展：

[
Q\rightarrow QP
]

也就是把原来只存在于 (Q) basis 中的多项式扩展到：

```text
q0, q1, ..., qL-1,
p0, p1, ..., pK-1
```

使用 (P) 的主要目的，是让 key switching 的乘法和缩放过程能够在一个更大的模数空间中执行，然后再通过 ModDown 回到 (Q)。

---

## 16. `auxBits`：单个辅助模数的目标位宽

OpenFHE 中用于控制每个 (p_j) 大小的参数常叫：

```text
auxBits
```

例如：

[
\text{auxBits}=60
]

表示每个辅助素数 (p_j) 大约是 60 bit。

和 (q_i) 类似，每个 (p_j) 也可以存进一个 64-bit word。

---

## 17. (K)：辅助模数数量

令：

[
K=\text{辅助 }P\text{ basis 的 tower 数}
]

OpenFHE 会根据最大的 HYBRID digit 位宽决定所需的辅助素数数量：

[
K=
\left\lceil
\frac{\max_j \operatorname{bits}(Q_j)}
{\text{auxBits}}
\right\rceil
]

在本例中：

```text
最大 digit 有 4 个 q tower
每个 q 约 60 bit
最大 digit 位宽约 240 bit
每个 p 约 60 bit
```

所以：

[
K=\left\lceil\frac{240}{60}\right\rceil=4
]

因此：

```text
P basis 有 4 个 tower
```

OpenFHE 源码也是根据最大 partition 的位宽和 `auxBits` 计算 `sizeP`。

### 为什么之前的 (K=3) 不成立

因为：

[
3\times60=180\text{ bit}
]

不足以覆盖最大约 240-bit 的 digit。

所以在这组参数下，合理的推导结果是：

[
K=4
]

---

## 18. (P)：完整辅助模数

[
P=\prod_{j=0}^{K-1}p_j
]

本例：

```text
K = 4
每个 p_j ≈ 60 bit
```

所以：

[
P\text{ 总位宽}\approx240\text{ bit}
]

需要注意：

```text
P 是一个数学上的乘积
硬件中仍按 4 个独立 p tower 保存
```

---

## 19. (QP)：扩展 RNS basis

HYBRID Key Switching 中，数据会从 (Q) basis 扩展到 (QP) basis：

[
QP=
{q_0,\ldots,q_{L-1},p_0,\ldots,p_{K-1}}
]

本例：

```text
Q towers = 10
P towers = 4
```

所以：

```text
QP towers = 14
```

---

## 20. (T)：扩展 basis 的总 tower 数

为了简化公式，定义：

[
T=L+K
]

本例：

[
T=10+4=14
]

### 为什么单独定义 (T)

因为 Key Switching 的核心 MAC 主要在完整 (QP) basis 上执行。

以后公式中经常出现：

[
dTN
]

它的意思是：

```text
digit 数
× QP tower 数
× 每个 tower 的 index 数
```

而不是一个新的密码学概念。

### (QP)-DCRTPoly 的大小

一个 (QP)-DCRTPoly 有 (T=14) 个 tower：

[
14\times512\text{ KiB}=7\text{ MiB}
]

---

# 六、Evaluation Key 参数

## 21. (A_j) 和 (B_j)

HYBRID evaluation key 对每个 digit 通常保存两个 (QP)-DCRTPoly：

[
A_j,\ B_j
]

其中：

[
j=0,1,\ldots,d-1
]

本例 (d=3)，所以 evaluation key 包含：

```text
A0, B0
A1, B1
A2, B2
```

共 6 个 (QP)-DCRTPoly。

每个 (QP)-DCRTPoly 为：

```text
7 MiB
```

所以 evaluation key payload 为：

[
6\times7\text{ MiB}=42\text{ MiB}
]

OpenFHE 中 evaluation key 的 `A` 和 `B` vector 长度确实等于 HYBRID partition 数，每个元素位于扩展的 (QP) basis。

### 它们在计算中怎么用

对第 (j) 个 digit 多项式 (D_j)：

[
R_0\mathrel{+}=D_jB_j
]

[
R_1\mathrel{+}=D_jA_j
]

这里的乘法是在每个 tower、每个 NTT index 上逐点进行。

---

# 七、RVV 硬件参数

现在开始讲硬件参数。这些不是 CKKS 参数。

---

## 22. VLEN：向量寄存器位宽

`VLEN` 是 RISC-V Vector 中一个向量寄存器的物理位宽。

例如：

[
\text{VLEN}=256\text{ bit}
]

表示一个向量寄存器总共能容纳 256 bit 数据。

### 它不等于一次永远处理 256 bit

实际 lane 数还取决于：

* `SEW`；
* `LMUL`；
* 当前 `vl`。

---

## 23. ELEN：单个向量元素支持的最大位宽

`ELEN` 表示硬件支持的最大元素位宽。

例如：

[
\text{ELEN}=64
]

表示硬件支持最大 64-bit 的向量元素。

这意味着可以使用：

```text
SEW = 8
SEW = 16
SEW = 32
SEW = 64
```

但不能直接使用标准的：

```text
SEW = 128
```

### 为什么这对 CKKS 很重要

CKKS residue 本身约 60 bit，可以放入 `SEW=64` 的 lane。

但两个 60-bit residue 相乘会产生约 120-bit 结果。

因此：

```text
输入 lane：64 bit 足够
乘积结果：需要 128 bit
```

这就是普通 RVV 数据类型和模乘实现之间的矛盾。

---

## 24. SEW：当前向量元素位宽

`SEW` 是当前这段向量代码选择的元素位宽。

对于 CKKS residue，通常取：

[
\text{SEW}=64
]

因为每个 residue 用 `uint64_t` 存储。

### VLEN 和 SEW 决定基础 lane 数

当：

```text
VLEN = 256 bit
SEW  = 64 bit
LMUL = 1
```

时：

[
\frac{256}{64}=4
]

所以一个向量寄存器可以容纳 4 个 residue。

---

## 25. LMUL：寄存器组倍数

`LMUL` 决定一条向量操作使用多少个物理向量寄存器组成一个逻辑寄存器组。

例如：

```text
LMUL = 1
```

表示使用一个物理向量寄存器。

如果：

```text
LMUL = 2
```

逻辑向量寄存器会占用两个物理向量寄存器，容量加倍。

在：

```text
VLEN = 256
SEW  = 64
LMUL = 2
```

时，理论最大元素数为：

[
2\times\frac{256}{64}=8
]

### 为什么暂时基线取 LMUL=1

为了先让模型简单：

```text
每条向量算术指令处理 4 个 residue
```

后续进行具体 kernel 寄存器分配时，再比较：

* LMUL=1；
* LMUL=2；
* 宽乘法需要的寄存器组；
* accumulator 数量；
* register pressure。

---

## 26. (V_{\text{lanes}})：每条向量指令处理的元素数

为了性能模型，定义：

[
V_{\text{lanes}}
================

\frac{\text{VLEN}}{\text{SEW}}\times\text{LMUL}
]

在当前基础假设：

```text
VLEN = 256
SEW  = 64
LMUL = 1
```

所以：

[
V_{\text{lanes}}=4
]

以后公式：

[
\frac{N}{V_{\text{lanes}}}
]

表示一个 tower 需要多少次向量循环。

本例：

[
\frac{65536}{4}=16384
]

即处理完整一个 tower，需要 16,384 个向量 block。

---

## 27. `vl`：当前实际有效向量长度

RVV 是 vector-length agnostic 的。

程序通常通过 `vsetvl` 设置本轮实际处理多少个元素。

当剩余元素足够多时：

```text
vl = VLMAX
```

本例基础场景可以理解为：

```text
vl = 4
```

处理数组尾部时，`vl` 可能小于 4。

因为：

[
65536
]

正好能被 4 整除，所以当前参数下没有 tail。

但未来如果：

* (N) 变化；
* 使用不同 LMUL；
* 处理非完整 buffer；

就需要考虑 tail。

---

## 28. RVV lane 映射

我们选择：

```text
一个向量映射同一 tower 中连续的 index
```

也就是：

```text
lane 0 → tower[t]
lane 1 → tower[t+1]
lane 2 → tower[t+2]
lane 3 → tower[t+3]
```

而不是：

```text
lane 0 → q0
lane 1 → q1
lane 2 → q2
lane 3 → q3
```

### 为什么不把不同 tower 放进不同 lane

因为不同 tower 使用不同模数：

```text
lane 0 模 q0
lane 1 模 q1
lane 2 模 q2
lane 3 模 q3
```

这会使每个 lane 需要不同的：

* 模数；
* Barrett 常量；
* Montgomery 常量；
* twiddle factor 规则。

而同一 tower 内：

```text
所有 lane 共用同一个 q_i
```

所以控制最简单，也适合 unit-stride load/store。

---

# 八、性能模型参数

下面这些不是算法参数，也不是 OpenFHE 参数，而是人为设定的硬件假设。

---

## 29. (f)：处理器频率

例如：

[
f=1\text{ GHz}
]

表示每秒：

[
10^9
]

个时钟周期。

如果一个 kernel 需要：

[
1,000,000\text{ cycles}
]

则在 1 GHz 下理论时间为：

[
1\text{ ms}
]

### 为什么先用 1 GHz

因为换算简单：

```text
1 M cycles = 1 ms
```

这不意味着最终芯片一定运行在 1 GHz。

---

## 30. (BW)：有效内存带宽

例如：

[
BW=51.2\text{ GB/s}
]

表示内核实际能够持续获得的内存吞吐。

这里强调“有效”，因为峰值带宽和实际有效带宽不同。

它受到：

* cache；
* DRAM；
* DMA；
* bank conflict；
* 访问连续性；
* 多核竞争；
* evaluation-key 布局

等影响。

内存时间近似为：

[
T_{\text{memory}}
=================

\frac{\text{总读写字节数}}{BW}
]

### 为什么需要它

一个加速器可能模乘很快，但如果 evaluation key 每次都要从外部存储读取 42 MiB，最终性能仍可能受带宽限制。

---

## 31. 模乘吞吐率

例如假设：

```text
每周期启动一条 vmodmul
```

这描述的是 throughput，而不是 latency。

需要区别：

```text
latency：
一条指令从发射到结果产生需要多少周期

throughput：
流水线稳定后，每隔多少周期可以再发射一条
```

例如：

```text
vmodmul latency    = 6 cycles
vmodmul throughput = 1 per cycle
```

表示单条结果需要 6 周期出现，但流水线填满后，每周期可以接受一条新指令。

性能模型通常主要看吞吐率，只要循环中有足够并行度隐藏 latency。

---

# 九、当前基线参数汇总

现在给出参数表。每一项都已经有了明确含义。

## CKKS 和 RNS 参数

| 符号           | 名称               |      基线值 | 意义                        |
| ------------ | ---------------- | -------: | ------------------------- |
| (N)          | Ring dimension   |   65,536 | 每个多项式/tower 的元素数量         |
| slots        | CKKS 槽数          |   32,768 | 用户可打包的复数数量                |
| (L)          | 当前 Q tower 数     |       10 | 当前 DCRTPoly 中有 10 个 (q_i) |
| (b_q)        | 单个 (q_i) 位宽      | 约 60 bit | residue 的数学模数位宽           |
| storage word | residue 存储宽度     |   64 bit | 每个 residue 占 8 字节         |
| (C)          | 普通密文 component 数 |        2 | 普通密文为 ((c_0,c_1))         |

## HYBRID 参数

| 符号          | 名称             |       基线值 | 意义                     |
| ----------- | -------------- | --------: | ---------------------- |
| (d)         | HYBRID digit 数 |         3 | 把 10 个 Q towers 分成 3 组 |
| (\alpha)    | 每组最大 tower 数   |         4 | (\lceil10/3\rceil=4)   |
| digit sizes | 各 digit 大小     | `[4,4,2]` | 三组分别包含的 tower 数        |
| `auxBits`   | 单个 (p_j) 位宽    |  约 60 bit | 辅助素数的目标位宽              |
| (K)         | P tower 数      |         4 | 辅助 basis 有 4 个模数       |
| (T)         | QP tower 总数    |        14 | (T=L+K=10+4)           |

## RVV 参数

| 参数    |     基线值 | 意义                   |
| ----- | ------: | -------------------- |
| VLEN  | 256 bit | 一个物理向量寄存器宽度          |
| ELEN  |  64 bit | 硬件支持的最大元素位宽          |
| SEW   |  64 bit | CKKS kernel 当前元素宽度   |
| LMUL  |       1 | 一个逻辑向量使用一个寄存器        |
| lanes |       4 | 每条向量指令处理 4 个 residue |
| (f)   |   1 GHz | 用于周期到时间换算            |
| (BW)  |     待比较 | 实际持续内存带宽             |

---

# 十、先用这些参数理解四个基础对象

现在只计算最基础的数据大小。

## 1. 一个 tower

[
N\times8
]

[
65536\times8=512\text{ KiB}
]

含义：

```text
某一个 q_i 下
长度为 65536 的 residue 数组
```

---

## 2. 一个 Q-DCRTPoly

[
L\times N\times8
]

[
10\times65536\times8=5\text{ MiB}
]

含义：

```text
一个多项式
在 10 个 q_i 下的 RNS 表示
```

---

## 3. 一个普通密文

[
C\times L\times N\times8
]

[
2\times10\times65536\times8=10\text{ MiB}
]

含义：

```text
c0 = 一个 5 MiB 的 DCRTPoly
c1 = 一个 5 MiB 的 DCRTPoly
```

---

## 4. 一个 QP-DCRTPoly

[
T\times N\times8
]

[
14\times65536\times8=7\text{ MiB}
]

含义：

```text
一个多项式
同时存在于 10 个 q tower
和 4 个 p tower 中
```

---

# 十一、下一步应该怎么算

建立完参数语义后，后续应严格按这个顺序推进：

```text
第一步：Raw Multiply
只分析两个二组件密文如何变成三组件

第二步：HYBRID digit decomposition
解释 c2 如何拆成 3 个 digit

第三步：ModUp
解释每个 digit 为什么从局部 Q basis 扩展到完整 QP basis

第四步：evaluation-key MAC
解释 3 个 digit 如何分别与 A/B key 相乘累加

第五步：ModDown
解释两个 QP 结果如何回到 Q

第六步：把所有操作量相加
得到一次完整 EvalMult
```

下一部分应从 **Raw Multiply** 开始，每引入一个公式前先解释公式中的对象和维度。


# 第一步：Raw Ciphertext Multiply

这一部分只讨论：

> 两个普通二组件 CKKS 密文，如何相乘并生成三组件密文。

暂时不讨论重线性化、ModUp、evaluation key 或 Rescale。

---

## 一、输入密文是什么

设有两个 CKKS 密文：

[
\mathrm{ct}_A=(a_0,a_1)
]

[
\mathrm{ct}_B=(b_0,b_1)
]

这里的：

* (a_0,a_1) 是第一个密文的两个 component；
* (b_0,b_1) 是第二个密文的两个 component；
* 每个 component 都是一个 `DCRTPoly`。

因此每个 component 的数据形状是：

```text
component[tower][index]
```

在当前基线参数下：

```text
L = 10       当前 Q basis 中有 10 个 tower
N = 65536    每个 tower 有 65536 个元素
```

所以：

```text
a0[10][65536]
a1[10][65536]
b0[10][65536]
b1[10][65536]
```

完整输入数据形状可以写成：

```text
input[密文][component][tower][index]
input[2][2][10][65536]
```

---

# 二、为什么普通密文有两个 component

CKKS 密文的解密关系可以简化理解为：

[
m\approx c_0+c_1s
]

其中：

* (m)：编码后的明文多项式；
* (s)：私钥多项式；
* (c_0,c_1)：密文的两个 component。

这里省略了噪声、缩放因子和取模等细节。

对于第一个密文：

[
m_A\approx a_0+a_1s
]

对于第二个密文：

[
m_B\approx b_0+b_1s
]

---

# 三、两个密文相乘后为什么出现三个 component

两个明文相乘：

[
m_A m_B
]

将密文表达式代入：

[
(a_0+a_1s)(b_0+b_1s)
]

展开：

[
a_0b_0+a_0b_1s+a_1b_0s+a_1b_1s^2
]

把相同私钥幂次的项合并：

[
a_0b_0+(a_0b_1+a_1b_0)s+(a_1b_1)s^2
]

于是定义三个新 component：

[
e_0=a_0b_0
]

[
e_1=a_0b_1+a_1b_0
]

[
e_2=a_1b_1
]

最终得到三组件密文：

[
(e_0,e_1,e_2)
]

其解密关系变成：

[
m_A m_B\approx e_0+e_1s+e_2s^2
]

这就是为什么：

```text
输入：两个二组件密文
输出：一个三组件密文
```

后续的重线性化就是把 (e_2s^2) 转换成只包含 (s^0) 和 (s^1) 的形式。

---

# 四、这里的“乘法”是什么乘法

(a_0b_0) 表面上是多项式乘法。

如果处于系数形式：

[
a(X)=\sum_{k=0}^{N-1}a_kX^k
]

[
b(X)=\sum_{k=0}^{N-1}b_kX^k
]

那么计算 (a(X)b(X)\bmod(X^N+1)) 是卷积运算。

直接计算需要大约：

[
O(N^2)
]

次标量乘法，代价很高。

OpenFHE 通常让参与同态乘法的 `DCRTPoly` 保持在：

```text
Format::EVALUATION
```

也就是 NTT 求值形式。

在求值形式下，多项式乘法变成逐点乘法：

[
\widehat c[k]=\widehat a[k]\widehat b[k]\bmod q_i
]

OpenFHE 的 `DCRTPoly` 乘法也要求两个输入位于 `EVALUATION` 格式，然后逐 tower 调用底层数组的逐点乘法。

因此 Raw Multiply 本身一般不做卷积，而是做大量独立的：

```text
64-bit residue × 64-bit residue mod q_i
```

---

# 五、tower 和 index 层面的真实计算

现在固定一个 tower：

[
i\in[0,L-1]
]

这个 tower 使用模数：

[
q_i
]

再固定一个 NTT index：

[
k\in[0,N-1]
]

在这个具体位置上，有四个输入 residue：

[
a_{0,i}[k]
]

[
a_{1,i}[k]
]

[
b_{0,i}[k]
]

[
b_{1,i}[k]
]

它们都属于同一个模数域：

[
\mathbb Z_{q_i}
]

这个位置需要计算：

[
e_{0,i}[k]
==========

a_{0,i}[k]\times b_{0,i}[k]\bmod q_i
]

[
e_{1,i}[k]
==========

\left(
a_{0,i}[k]\times b_{1,i}[k]
+
a_{1,i}[k]\times b_{0,i}[k]
\right)\bmod q_i
]

[
e_{2,i}[k]
==========

a_{1,i}[k]\times b_{1,i}[k]\bmod q_i
]

注意：

> 不同 index 之间没有数据依赖。

所以固定一个 tower 后，全部 (N) 个 index 可以并行处理。

---

# 六、OpenFHE 实际采用几次多项式乘法

对于两个二组件密文，OpenFHE 的核心代码逻辑是：

```cpp
e0 = a0 * b0;
e1 = a0 * b1;
e1 += a1 * b0;
e2 = a1 * b1;
```

因此总共是：

```text
4 次 DCRTPoly 逐点乘法
1 次 DCRTPoly 逐点加法
```

对应关系是：

| 输出        | 计算       |
| --------- | -------- |
| (e_0)     | (a_0b_0) |
| (e_1) 第一项 | (a_0b_1) |
| (e_1) 第二项 | (a_1b_0) |
| (e_2)     | (a_1b_1) |

OpenFHE 源码明确采用了这四次乘法构造三个输出 component。

---

# 七、每个 tower-index 点需要多少算术

对固定的：

```text
tower i
index k
```

需要：

```text
4 次 modular multiply
1 次 modular add
```

即：

[
4\text{ ModMul}+1\text{ ModAdd}
]

这里的“1 次 modular multiply”不是一条普通整数乘法。

对于约 60-bit 模数，通常至少包含：

```text
1. 64×64 → 128 bit 乘积
2. 模约简或 Barrett/Montgomery reduction
3. 得到小于 q_i 的结果
```

因此：

```text
2,621,440 次 modular multiply
```

不等于简单的：

```text
2,621,440 条普通 mul 指令
```

一个 modular multiply 可能需要多条标准整数或 RVV 指令。

---

# 八、完整标量运算次数

每个 tower 有：

[
N
]

个 index。

一共有：

[
L
]

个 tower。

所以总计算点数量是：

[
L\times N
]

在当前基线中：

[
L\times N
=========

# 10\times65536

655,360
]

---

## 1. 模乘次数

每个点有 4 次模乘：

[
M_{\text{raw}}=4LN
]

代入：

[
M_{\text{raw}}
==============

4\times10\times65536
]

[
M_{\text{raw}}
==============

2,621,440
]

所以 Raw Multiply 总共有：

```text
2,621,440 次标量模乘
```

---

## 2. 模加次数

只有 (e_1) 需要把两个乘积相加。

每个 tower-index 点有一次模加：

[
A_{\text{raw}}=LN
]

代入：

[
A_{\text{raw}}
==============

# 10\times65536

655,360
]

所以共有：

```text
655,360 次标量模加
```

---

# 九、为什么不是三次模乘

从输出数量看，容易误以为：

```text
e0 一个乘法
e1 一个乘法
e2 一个乘法
```

但 (e_1) 实际包含两个交叉项：

[
e_1=a_0b_1+a_1b_0
]

所以：

```text
e0：1 次乘法
e1：2 次乘法
e2：1 次乘法
```

总计：

[
1+2+1=4
]

理论上可以考虑类似 Karatsuba 的三乘法形式：

[
t=(a_0+a_1)(b_0+b_1)
]

[
e_1=t-a_0b_0-a_1b_1
]

这样是：

```text
3 次乘法
更多次加减
```

但 OpenFHE 当前这条基础路径使用的是直接四乘法形式。

对硬件来说是否采用三乘法，需要比较：

* 模乘成本；
* 模加成本；
* 额外临时数组；
* 输入重复读取；
* reduction 策略；
* 寄存器和带宽压力。

不能只看乘法次数。

---

# 十、RVV 如何映射

当前假设：

```text
VLEN = 256 bit
SEW  = 64 bit
LMUL = 1
```

所以每条向量最多容纳：

[
\frac{256}{64}=4
]

个 residue。

定义：

[
V_{\text{lanes}}=4
]

---

## 1. lane 映射

固定同一个 tower (i)，让四个 lane 对应连续 index：

```text
lane 0 → index k
lane 1 → index k+1
lane 2 → index k+2
lane 3 → index k+3
```

例如：

```text
va0 = a0[i][k : k+3]
va1 = a1[i][k : k+3]
vb0 = b0[i][k : k+3]
vb1 = b1[i][k : k+3]
```

所有 lane 使用相同模数：

[
q_i
]

因此硬件可以把：

* (q_i)；
* Barrett 常量；
* Montgomery 常量；

放在标量寄存器、专用模数寄存器或广播寄存器中。

---

## 2. 为什么 tower 由外层循环处理

推荐循环结构：

```cpp
for (tower = 0; tower < L; ++tower) {
    q = modulus[tower];

    for (index = 0; index < N; index += vl) {
        // RVV kernel
    }
}
```

这样在处理完整一个 tower 时：

```text
q 始终不变
reduction 常量始终不变
数据地址连续
```

进入下一个 tower 时，再更换模数上下文。

---

# 十一、基础 RVV kernel

先不使用融合模乘累加指令。

```cpp
for (size_t tower = 0; tower < L; ++tower) {
    const uint64_t q = modulus[tower];

    for (size_t k = 0; k < N; k += vl) {
        va0 = load(a0[tower] + k);
        va1 = load(a1[tower] + k);
        vb0 = load(b0[tower] + k);
        vb1 = load(b1[tower] + k);

        ve0 = vmodmul(va0, vb0, q);

        vt0 = vmodmul(va0, vb1, q);
        vt1 = vmodmul(va1, vb0, q);
        ve1 = vmodadd(vt0, vt1, q);

        ve2 = vmodmul(va1, vb1, q);

        store(e0[tower] + k, ve0);
        store(e1[tower] + k, ve1);
        store(e2[tower] + k, ve2);
    }
}
```

每个向量 block 的算术指令是：

```text
4 条 vmodmul
1 条 vmodadd
```

---

# 十二、一个 tower 需要多少个向量 block

每个 tower 有：

[
N=65536
]

个元素。

每个向量处理：

[
4
]

个元素。

所以每个 tower 的向量循环次数是：

[
B_{\text{tower}}
================

\frac{N}{V_{\text{lanes}}}
]

[
B_{\text{tower}}
================

# \frac{65536}{4}

16,384
]

共有 (L=10) 个 tower，因此总向量 block 数：

[
B_{\text{total}}
================

L\frac{N}{V_{\text{lanes}}}
]

[
B_{\text{total}}
================

# 10\times16,384

163,840
]

---

# 十三、基础 RVV 算术指令数量

每个向量 block 使用：

```text
4 条 vmodmul
1 条 vmodadd
```

所以：

## `vmodmul`

[
4\times163,840
==============

655,360
]

## `vmodadd`

[
1\times163,840
==============

163,840
]

## 合计

[
655,360+163,840
===============

819,200
]

因此基础自定义指令方案需要：

```text
655,360 条 vmodmul
163,840 条 vmodadd
819,200 条向量模算术指令
```

这里还没有计算：

* load；
* store；
* 地址更新；
* 循环控制；
* `vsetvl`；
* 模数上下文切换。

---

# 十四、加入 `vmodmac` 后有什么变化

假设定义融合指令：

[
vd[i]
=====

vd[i]+vs_1[i]vs_2[i]\bmod q
]

对于 (e_1)，可以这样计算：

```cpp
ve1 = vmodmul(va0, vb1, q);
ve1 = vmodmac(ve1, va1, vb0, q);
```

于是每个向量 block：

```text
e0：1 条 vmodmul
e1：1 条 vmodmul + 1 条 vmodmac
e2：1 条 vmodmul
```

合计：

```text
3 条 vmodmul
1 条 vmodmac
```

不再需要单独的 `vmodadd`。

---

## 指令数量

### `vmodmul`

[
3\times163,840
==============

491,520
]

### `vmodmac`

[
163,840
]

### 合计

[
491,520+163,840
===============

655,360
]

从基础方案的：

[
819,200
]

降低到：

[
655,360
]

向量算术指令数量下降：

[
\frac{819200-655360}{819200}
=20%
]

但这不代表总执行时间一定下降 20%，因为最终还可能受到：

* 内存带宽；
* 模乘流水线吞吐；
* load/store 单元；
* 128-bit reduction；

限制。

---

# 十五、输入和输出数据量

一个普通输入密文大小为：

[
2LN\times8
==========

10\text{ MiB}
]

两个输入密文共：

[
20\text{ MiB}
]

Raw Multiply 输出三个 component：

[
3LN\times8
==========

15\text{ MiB}
]

因此理想融合 kernel 的最低数据流量是：

[
20\text{ MiB read}
+
15\text{ MiB write}
]

即：

[
35\text{ MiB}
]

---

## 按单个 tower-index 点理解

在固定的：

```text
tower i
index k
```

位置，需要读取：

```text
a0[i][k]   8 B
a1[i][k]   8 B
b0[i][k]   8 B
b1[i][k]   8 B
```

输入合计：

[
4\times8=32\text{ B}
]

写出：

```text
e0[i][k]   8 B
e1[i][k]   8 B
e2[i][k]   8 B
```

输出合计：

[
3\times8=24\text{ B}
]

总计：

[
32+24=56\text{ B}
]

全部 (LN=655360) 个点：

[
56\times655360
==============

36,700,160\text{ B}
]

换算为二进制 MiB：

[
\frac{36,700,160}{1,048,576}
============================

35\text{ MiB}
]

---

# 十六、35 MiB 为什么只是理论下界

35 MiB 假设：

```text
每个输入只读取一次
每个输出只写入一次
全部四个乘积在同一个融合 kernel 中完成
中间结果保存在向量寄存器
```

但 OpenFHE 当前逻辑上是四次独立的 `DCRTPoly` 乘法：

```cpp
e0 = a0 * b0;
e1 = a0 * b1;
e1 += a1 * b0;
e2 = a1 * b1;
```

这可能产生额外流量，例如：

* `a0` 被读取两次；
* `a1` 被读取两次；
* `b0` 被读取两次；
* `b1` 被读取两次；
* `a1*b0` 产生临时 DCRTPoly；
* `e1` 被写出后再次读入并累加；
* allocator 和对象构造产生额外开销。

所以：

```text
35 MiB = 理想融合 RVV kernel 的最低数据流量
```

而不是未经修改的 OpenFHE C++ 执行路径的实际 DRAM 流量。

---

# 十七、融合 kernel 的重要性

如果把四次乘法分别作为四个完整 kernel 执行，输入读取量近似是：

```text
a0 × b0
a0 × b1
a1 × b0
a1 × b1
```

每次乘法读取两个 DCRTPoly：

[
4\times2\times5\text{ MiB}
==========================

40\text{ MiB}
]

还要考虑：

* 四个乘积的写出；
* 中间项读回；
* (e_1) 的加法；
* 最终输出。

而融合实现只需要读取四个输入 component：

[
4\times5\text{ MiB}
===================

20\text{ MiB}
]

因此对 RVV 加速器而言，Raw Multiply 的第一项优化不只是模乘指令，还包括：

> 把四个多项式乘法和交叉项相加融合成一次遍历。

---

# 十八、Raw Multiply 的数据依赖

每个 tower-index 点内部存在：

```text
e1 依赖两个乘积
```

但不同点之间完全独立：

```text
e0[i][k] 与 e0[i][k+1] 无依赖
不同 tower 之间无依赖
```

所以并行维度包括：

```text
1. index SIMD 并行
2. tower 并行
3. 多个模乘流水线并行
4. component 计算并行
```

最自然的 RVV 方式是 index SIMD。

tower 并行可以进一步通过：

* 多核；
* 多个向量执行单元；
* 多个 accelerator engine；

实现。

---

# 十九、Raw Multiply 是否需要 NTT

需要区分两个问题。

## 情况一：输入已经是求值形式

这是同态运算中的常见情况。

Raw Multiply 只执行：

```text
逐点模乘
逐点模加
```

不需要额外 NTT。

## 情况二：输入是系数形式

则必须先将每个输入 component 的每个 tower 转成求值形式。

两个二组件密文共有：

[
2\times2\times L=4L
]

个 tower。

在 (L=10) 时，需要最多：

```text
40 个正向 NTT
```

然后才能逐点相乘。

但 OpenFHE 通常会尽量让同态运算数据保持 `EVALUATION` 格式，避免每次乘法都重新 NTT。

因此当前 Raw Multiply 模型假设：

```text
a0、a1、b0、b1 都已经处于 EVALUATION 格式
```

---

# 二十、Raw Multiply 的输出状态

完成后得到：

```text
e0[L][N]
e1[L][N]
e2[L][N]
```

当前基线：

```text
e0[10][65536]
e1[10][65536]
e2[10][65536]
```

三个输出仍然位于：

```text
Q basis
EVALUATION format
```

总大小为：

```text
15 MiB
```

此时：

* (e_0) 对应私钥幂 (s^0)；
* (e_1) 对应私钥幂 (s^1)；
* (e_2) 对应私钥幂 (s^2)。

后续 HYBRID 重线性化只需要重点处理：

[
e_2
]

因为它是导致密文从二组件膨胀到三组件的部分。

---

# 二十一、本阶段参数与结果汇总

## 输入参数

| 参数          |      数值 | 意义                   |
| ----------- | ------: | -------------------- |
| (N)         |  65,536 | 每个 tower 的 index 数   |
| (L)         |      10 | 当前 Q tower 数         |
| component 数 |     2+2 | 两个输入密文各有两个 component |
| residue 存储  |     8 B | 每个元素使用 `uint64_t`    |
| VLEN        | 256 bit | 向量寄存器宽度              |
| SEW         |  64 bit | 每个向量元素宽度             |
| lanes       |       4 | 每条向量指令处理四个 index     |

## 算法结果

| 项目             |        数量 |
| -------------- | --------: |
| 标量模乘           | 2,621,440 |
| 标量模加           |   655,360 |
| 向量 block       |   163,840 |
| 基础向量算术指令       |   819,200 |
| 使用 `vmodmac` 后 |   655,360 |
| 两个输入密文大小       |    20 MiB |
| 三组件输出大小        |    15 MiB |
| 理想最低总数据流量      |    35 MiB |

---

# 二十二、这一阶段最重要的结论

Raw Multiply 的本质不是复杂的跨 tower 运算，而是：

```text
固定一个 tower
→ 设置模数 q_i
→ 连续遍历 N 个 index
→ 每个位置做四次模乘和一次模加
```

它具有非常规则的特征：

```text
unit-stride load/store
同一向量内共享模数
没有跨 index 数据依赖
没有跨 tower 数据依赖
适合完全融合
```

因此它是最容易映射到 RVV 的 CKKS kernel。

推荐的第一版实现目标是：

```text
fused_raw_mult:
    输入 4 条连续 residue stream
    输出 3 条连续 residue stream
    使用 vmodmul + vmodmac
    每个输入只读取一次
```

下一阶段是 **HYBRID digit decomposition**：解释为什么只处理 (e_2)，以及 (e_2) 的 10 个 (Q) towers 如何被拆成 `[4,4,2]` 三个 digit。


# 第二步：HYBRID Key Switching 的第一阶段 —— Digit Decomposition

上一部分我们得到：

[
(e_0,e_1,e_2)
]

其中：

* (e_0)：对应 (s^0)
* (e_1)：对应 (s^1)
* (e_2)：对应 (s^2)

现在的问题是：

> 如何把 (e_2s^2) 消掉，使密文重新变成只有两个 component？

答案是：

**Key Switching（密钥切换）**

而 OpenFHE 当前采用的是：

**HYBRID Key Switching**

这一部分只讲第一步：

> 把需要切换的多项式 (e_2) 分解成多个 digit。

暂时不讲 evaluation key 乘法。

---

# 一、为什么需要 Key Switching

Raw Multiply 后：

[
ct=(e_0,e_1,e_2)
]

解密：

[
m=e_0+e_1s+e_2s^2
]

问题：

普通 CKKS 密文希望保持：

[
m=c_0+c_1s
]

也就是：

```text
component 数 = 2
```

但是现在：

```text
component 数 = 3
```

多出来：

[
e_2s^2
]

怎么办？

---

## 思路

如果我们有一个辅助密钥：

[
s^2 \rightarrow s
]

那么可以把：

[
e_2s^2
]

转换成：

[
\text{某个多项式}
+
\text{某个多项式}\times s
]

最终：

[
(c_0',c_1')
]

重新变成二组件密文。

这个辅助密钥就是：

```text
evaluation key
relinearization key
```

---

# 二、为什么不能直接处理 (e_2)

现在：

[
e_2
]

本身是一个：

[
Q
]

模数下的 DCRTPoly。

也就是：

```text
e2[tower][index]
```

当前：

```text
e2[10][65536]
```

看起来很简单。

问题在于：

evaluation key 不直接存：

[
s^2
]

而是存：

[
s^2
]

经过特殊编码后的多个版本。

原因：

如果直接处理：

[
e_2s^2
]

需要在大模数：

[
Q
]

上进行密钥转换。

但是：

[
Q
]

有：

[
600\text{ bit}
]

左右。

硬件无法直接操作一个 600-bit 数。

所以必须利用 RNS：

把 (e_2) 拆开。

---

# 三、什么叫 digit decomposition

先看一个简单整数例子。

假设：

[
x=123456
]

如果选择 base：

[
B=1000
]

可以写成：

[
x=123\times1000^1+456\times1000^0
]

也就是：

[
x=d_1B+d_0
]

其中：

```text id="bf6d95"
digit 0 = 456
digit 1 = 123
```

这叫：

```text
digit decomposition
```

---

# 四、CKKS 中的 decomposition 类似吗？

类似，但是 CKKS 不是十进制拆数字。

它拆的是：

[
Q=q_0q_1...q_9
]

这些 RNS tower。

---

当前：

[
L=10
]

所以：

[
Q=q_0q_1...q_9
]

我们设置：

[
d=3
]

表示：

把 10 个 tower 分成三个 partition。

---

# 五、HYBRID 的三个 digit

根据：

[
\alpha=
\lceil L/d\rceil
]

计算：

[
\alpha=
\lceil10/3\rceil
]

得到：

[
\alpha=4
]

意思：

每个 digit 最多包含 4 个 Q tower。

因此：

## Digit 0

包含：

[
q_0,q_1,q_2,q_3
]

记作：

[
Q_0
]

---

## Digit 1

包含：

[
q_4,q_5,q_6,q_7
]

记作：

[
Q_1
]

---

## Digit 2

包含：

[
q_8,q_9
]

记作：

[
Q_2
]

所以：

整体：

```text
Q = Q0 × Q1 × Q2
```

其中：

```text
id="h3m8p0"
Q0 ≈ 240 bit
Q1 ≈ 240 bit
Q2 ≈ 120 bit
```

---

# 六、e2 在内存中是什么样

Raw Multiply 输出：

[
e_2
]

当前：

```text
e2[10][65536]
```

展开：

```text
tower 0 : q0 residue array
tower 1 : q1 residue array
tower 2 : q2 residue array
...
tower 9 : q9 residue array
```

也就是：

```text
e2
 |
 +-- q0
 +-- q1
 +-- q2
 +-- q3
 +-- q4
 +-- q5
 +-- q6
 +-- q7
 +-- q8
 +-- q9
```

---

HYBRID decomposition 后：

变成：

```text
digit 0:
    q0
    q1
    q2
    q3

digit 1:
    q4
    q5
    q6
    q7

digit 2:
    q8
    q9
```

数据形状：

以前：

```text
e2[tower][index]
```

现在逻辑上：

```text
digit[tower_inside_digit][index]
```

---

# 七、为什么要分 digit，而不是一个 tower 一个 digit

一个自然想法：

10 个 tower：

直接：

```text
digit0=q0
digit1=q1
...
digit9=q9
```

也就是：

[
d=10
]

为什么不用？

---

因为：

## 好处

每个 digit 很小。

但是：

evaluation key 数量增加。

---

Evaluation key 大小近似：

[
2d(QP)
]

也就是说：

digit 数越多：

需要保存：

[
A_0,B_0
]

[
A_1,B_1
]

...

更多 key。

---

假设：

### d=10

需要：

[
20
]

个 (QP)-DCRTPoly。

### d=3

只需要：

[
6
]

个 (QP)-DCRTPoly。

---

所以：

```text
d 小:
    key 小
    MAC 少
    但每个 digit 大

d 大:
    digit 小
    但 key 大
```

HYBRID 就是在这里找平衡。

---

# 八、OpenFHE 为什么叫 HYBRID

传统 Key Switching 有两种极端：

---

## 方法1：Power-of-base decomposition

例如：

[
x=x_0B^0+x_1B^1+...
]

digit 数很多。

类似：

```text
10-bit base
很多 digit
```

优点：

key 小。

缺点：

MAC 次数多。

---

## 方法2：RNS decomposition

直接：

一个 tower 一个 digit。

例如：

```text
q0
q1
q2
...
q9
```

优点：

计算简单。

缺点：

key 大。

---

HYBRID：

把多个 tower 合成一个 digit。

例如：

```text
4 towers
4 towers
2 towers
```

所以：

既利用 RNS，又减少 digit 数。

---

# 九、数学表示

原来的：

[
e_2\in R_Q
]

现在拆成：

[
e_2=
e_{2,0}+e_{2,1}Q_0+e_{2,2}Q_0Q_1
]

类似：

[
x=d_0+d_1B+d_2B^2
]

但是这里的 base 不是整数：

而是：

[
Q_i
]

---

其中：

[
e_{2,0}
]

主要位于：

[
Q_0
]

basis。

[
e_{2,1}
]

主要位于：

[
Q_1
]

basis。

[
e_{2,2}
]

主要位于：

[
Q_2
]

basis。

---

# 十、硬件角度：digit decomposition 做了什么

从 RVV 角度：

它不是简单复制数组。

它需要：

```text
输入:
e2[q0,q1,...,q9]

输出:
digit0[q0,q1,q2,q3]
digit1[q4,q5,q6,q7]
digit2[q8,q9]
```

如果只是物理重排：

非常简单。

但是后续 Key Switching 需要：

每个 digit 变成：

完整：

[
QP
]

basis。

也就是说：

digit0：

原来：

```text
q0 q1 q2 q3
```

需要扩展成：

```text
q0 q1 q2 q3 q4 q5 q6 q7 q8 q9 p0 p1 p2 p3
```

这就是下一步：

# ModUp

---

# 十一、当前阶段的数据尺寸

现在只看 decomposition 本身。

输入：

[
e_2
]

大小：

[
L\times N\times8
]

即：

[
10\times65536\times8
]

=5 MiB。

---

分成三个 digit：

### Digit0

4 towers：

[
4\times65536\times8
]

=2 MiB

### Digit1

同样：

=2 MiB

### Digit2

2 towers：

=1 MiB

总和：

[
2+2+1=5\text{ MiB}
]

没有增加数据量。

只是重新组织视图。

---

# 十二、RVV 映射

这里非常关键。

因为：

digit decomposition 本身可以非常适合 RVV。

---

输入：

```text
e2:
tower-major

[q0][index]
[q1][index]
...
[q9][index]
```

输出逻辑：

```text
digit-major

digit0:
 q0 q1 q2 q3

digit1:
 q4 q5 q6 q7

digit2:
 q8 q9
```

如果内存布局本来就是：

```text
[tower][index]
```

那么：

digit0:

只需要读取连续 tower。

不需要计算。

---

## 最简单实现

软件循环：

```cpp
for(digit=0; digit<3; digit++)
{
    for(tower in digit)
    {
        memcpy(
            digit_buffer,
            e2[tower]
        );
    }
}
```

---

## RVV 可以做什么？

连续 index：

```text
lane0 index0
lane1 index1
lane2 index2
lane3 index3
```

执行：

```text
vector load
vector store
```

即可。

这里：

```text
没有模乘
没有 reduction
没有 NTT
```

所以：

它不是计算热点。

---

# 十三、但是为什么它仍然重要？

因为真正的问题是：

下一步 ModUp。

---

Digit decomposition 后：

我们有：

```text
digit0:
 q0 q1 q2 q3

digit1:
 q4 q5 q6 q7

digit2:
 q8 q9
```

但是 evaluation key 在：

[
QP
]

basis：

```text
q0...q9,p0...p3
```

所以每个 digit 必须扩展：

例如：

Digit0：

从：

```text
[q0,q1,q2,q3]
```

变成：

```text
[q0,q1,q2,q3,q4,q5,q6,q7,q8,q9,p0,p1,p2,p3]
```

这一步：

不是 copy。

需要：

* CRT basis extension；
* 大量模乘；
* Barrett reduction；
* 跨 tower 数据依赖。

这才是 RVV 真正困难的地方。

---

# 十四、本阶段总结

现在我们知道：

## 输入

Raw Multiply：

[
(e_0,e_1,e_2)
]

其中：

[
e_2\in Q
]

---

## 目标

把：

[
e_2s^2
]

转换成：

[
c_0+c_1s
]

---

## 第一阶段

HYBRID decomposition：

[
Q=q_0...q_9
]

拆成：

[
Q_0=q_0q_1q_2q_3
]

[
Q_1=q_4q_5q_6q_7
]

[
Q_2=q_8q_9
]

得到：

```text
3 个 digit
```

---

## 对 RVV 的意义

Digit decomposition：

特点：

```text
计算量低
访存规则
容易 vectorize
不是主要瓶颈
```

真正瓶颈：

下一阶段：

[
Q_i\rightarrow QP
]

也就是：

# ModUp / Basis Extension

那里才会出现：

* 跨 tower；
* 大量模乘；
* Barrett reduction；
* 128-bit accumulator；
* RVV 自定义指令需求。

下一部分进入 **HYBRID Key Switching 第二阶段：ModUp（Q→QP）**。这会是第一个真正需要设计 RVV 模算术加速器的阶段。


# 第三步：ModUp——把一个 digit 扩展到完整 (QP) basis

这一部分就是你刚才总结的：

> 从一组数组中取出同一位置的 residue，组合运算，算出这个位置在其他模数下应该是什么值。

它是 HYBRID Key Switching 中第一个真正复杂的阶段。

---

## 一、ModUp 的输入和输出是什么

仍以第 0 个 digit 为例。

它原来包含四个 tower：

```text
digit 0:
q0 tower
q1 tower
q2 tower
q3 tower
```

也就是同一个 digit 多项式在四个模数下的表示：

[
D_0^{(q_0)},D_0^{(q_1)},D_0^{(q_2)},D_0^{(q_3)}
]

但是 evaluation key 位于完整的 (QP) basis：

```text
q0 q1 q2 q3 q4 q5 q6 q7 q8 q9 p0 p1 p2 p3
```

所以 `digit 0` 也必须扩展成 14 个 tower：

```text
已有：
q0 q1 q2 q3

需要算出：
q4 q5 q6 q7 q8 q9 p0 p1 p2 p3
```

ModUp 的作用就是：

[
{q_0,q_1,q_2,q_3}
\longrightarrow
{q_0,\ldots,q_9,p_0,\ldots,p_3}
]

这里不是把数值“变大”，而是给同一个 digit 增加更多模数下的 residue 表示。

---

# 二、先理解“同一个数的不同 residue”

假设某一个多项式系数的真实整数代表值是：

[
x
]

在 digit 0 的四个 tower 中，我们保存：

[
x_0=x\bmod q_0
]

[
x_1=x\bmod q_1
]

[
x_2=x\bmod q_2
]

[
x_3=x\bmod q_3
]

现在我们不知道完整的大整数 (x)，但根据 CRT，这四个 residue 可以唯一确定：

[
x\bmod Q_0
]

其中：

[
Q_0=q_0q_1q_2q_3
]

于是，我们可以计算这个代表值在另一个模数下的 residue，例如：

[
x\bmod q_4
]

或者：

[
x\bmod p_0
]

这就是 basis extension。

可以直观理解为：

```text
已知同一个数的：
x mod q0
x mod q1
x mod q2
x mod q3

推导：
x mod q4
x mod q5
...
x mod p0
x mod p1
...
```

没有真的先构造一个约 240-bit 的大整数再取模，而是直接用 RNS 公式计算目标 residue。

---

# 三、为什么要先执行 INTT

Raw Multiply 之后，(e_2) 一般处于 NTT 求值形式。

此时：

```text
tower[index]
```

中的 `index` 表示 NTT 求值点，不直接表示多项式系数。

但是 basis conversion 的逻辑要求：

```text
q0 tower 的 coefficient k
q1 tower 的 coefficient k
q2 tower 的 coefficient k
q3 tower 的 coefficient k
```

确实是同一个多项式系数在不同模数下的 residue。

因此必须先执行：

[
\text{INTT}
]

将这些 tower 从：

```text
EVALUATION / NTT format
```

转成：

```text
COEFFICIENT format
```

转换后数据才具有这种对应关系：

```text
                 coefficient index
                 k       k+1      k+2
q0 tower       x0[k]   x0[k+1]  x0[k+2]
q1 tower       x1[k]   x1[k+1]  x1[k+2]
q2 tower       x2[k]   x2[k+1]  x2[k+2]
q3 tower       x3[k]   x3[k+1]  x3[k+2]
```

每一列表示同一个多项式系数。

OpenFHE 的 HYBRID 路径也确实先把当前 digit 的源 towers 转成系数形式，然后调用 `ApproxSwitchCRTBasis` 生成补集 towers。

---

# 四、固定一个 coefficient 时具体算什么

现在固定 coefficient 位置 (k)。

从四个源 tower 中取出：

[
x_0=D_0^{(q_0)}[k]
]

[
x_1=D_0^{(q_1)}[k]
]

[
x_2=D_0^{(q_2)}[k]
]

[
x_3=D_0^{(q_3)}[k]
]

目标是计算，例如：

[
y=D_0^{(p_0)}[k]
]

也就是同一个 coefficient 在 (p_0) 下的 residue。

---

## 1. 预先准备 CRT 常数

定义 digit 的复合模数：

[
Q_0=q_0q_1q_2q_3
]

对于每个源模数 (q_i)，定义：

[
\widehat Q_i=\frac{Q_0}{q_i}
]

还需要预计算：

[
\widehat Q_i^{-1}\bmod q_i
]

以及：

[
\widehat Q_i\bmod p_0
]

这些数只由模数组合决定，不随 ciphertext 改变，因此可以在参数生成阶段提前算好。

---

## 2. 输入 residue 先乘逆元

对每个源 residue：

[
u_i
===

x_i
\left(\widehat Q_i^{-1}\bmod q_i\right)
\bmod q_i
]

得到：

[
u_0,u_1,u_2,u_3
]

这是四次“乘预计算常数并模 (q_i)”的操作。

---

## 3. 映射到目标模数

然后计算：

[
y
=

\sum_{i=0}^{3}
u_i
\left(\widehat Q_i\bmod p_0\right)
\bmod p_0
]

展开就是：

[
y=
u_0C_{0,p_0}
+
u_1C_{1,p_0}
+
u_2C_{2,p_0}
+
u_3C_{3,p_0}
\bmod p_0
]

其中：

[
C_{i,p_0}=\widehat Q_i\bmod p_0
]

因此，算出一个目标 residue 的核心操作是：

```text
4 个源 residue
→ 各自乘 CRT 常数
→ 累加
→ 对目标模数做 reduction
```

如果目标换成 (q_4)，公式完全一样，只是目标常数和目标模数换了：

[
D_0^{(q_4)}[k]
==============

\sum_i u_iC_{i,q_4}
\bmod q_4
]

---

# 五、一个 coefficient 要生成多少个目标值

对于 digit 0：

```text
源 towers:
q0 q1 q2 q3
```

完整 (QP) 有 14 个 tower。

源 tower 不需要重新计算，因此需要生成：

```text
q4 q5 q6 q7 q8 q9
p0 p1 p2 p3
```

一共：

[
10
]

个目标 residue。

所以，对于一个 coefficient (k)，逻辑上是：

```text
读取 4 个源 residue

计算：
1 个 q4 residue
1 个 q5 residue
1 个 q6 residue
1 个 q7 residue
1 个 q8 residue
1 个 q9 residue
1 个 p0 residue
1 个 p1 residue
1 个 p2 residue
1 个 p3 residue
```

每个目标值都依赖同样的四个源 residue，只是使用不同的 CRT 常数和目标模数。

---

# 六、RVV 中如何处理四个连续 coefficient

现在一次处理四个连续位置：

[
k,k+1,k+2,k+3
]

从四个源 tower 各加载一个向量：

```text
v0 = q0[k : k+3]
v1 = q1[k : k+3]
v2 = q2[k : k+3]
v3 = q3[k : k+3]
```

寄存器内的对应关系是：

```text
              lane 0      lane 1      lane 2      lane 3

v0 / q0       x0[k]       x0[k+1]     x0[k+2]     x0[k+3]
v1 / q1       x1[k]       x1[k+1]     x1[k+2]     x1[k+3]
v2 / q2       x2[k]       x2[k+1]     x2[k+2]     x2[k+3]
v3 / q3       x3[k]       x3[k+1]     x3[k+2]     x3[k+3]
```

因此：

```text
所有寄存器的 lane 0
→ 都对应 coefficient k

所有寄存器的 lane 1
→ 都对应 coefficient k+1
```

这就是你之前说的“位置能够对齐”。

---

# 七、先计算四个中间向量

对每个源 tower，乘它自己的 CRT 逆元：

```text
u0 = v0 × inv0 mod q0
u1 = v1 × inv1 mod q1
u2 = v2 × inv2 mod q2
u3 = v3 × inv3 mod q3
```

得到四个向量：

```text
u0 u1 u2 u3
```

每个向量仍然保存四个连续 coefficient。

例如：

```text
u0 lane 0
=
x0[k] × inv0 mod q0
```

```text
u0 lane 1
=
x0[k+1] × inv0 mod q0
```

它们之间没有 lane 交叉。

---

# 八、计算一个目标 tower

例如现在生成 `p0 tower` 的四个位置。

需要：

[
acc=
u_0C_{0,p_0}
+
u_1C_{1,p_0}
+
u_2C_{2,p_0}
+
u_3C_{3,p_0}
]

可以概念性写成：

```cpp
acc128 = 0;

acc128 += u0 * C0_p0;
acc128 += u1 * C1_p0;
acc128 += u2 * C2_p0;
acc128 += u3 * C3_p0;

vp0 = reduce_mod_p0(acc128);
```

其中：

```text
acc128 lane 0
```

保存 coefficient (k) 的宽累加值；

```text
acc128 lane 1
```

保存 coefficient (k+1) 的宽累加值。

各 lane 完全独立。

最终：

```text
vp0 =
[
 D0^(p0)[k],
 D0^(p0)[k+1],
 D0^(p0)[k+2],
 D0^(p0)[k+3]
]
```

然后把 `vp0` 连续写入 `p0 tower`。

---

# 九、为什么需要 128-bit accumulator

每个 (u_i) 和 CRT 常数都接近 60 bit。

一次乘积可能接近：

[
2^{60}\times2^{60}=2^{120}
]

四个乘积相加需要额外约两位：

[
4\times2^{120}=2^{122}
]

所以不能只用 64-bit accumulator。

需要近似：

```text
64 × 64 → 128 bit
128-bit accumulation
128-bit Barrett reduction
```

这就是为什么 basis conversion 比普通逐点模乘更难。

普通逐点模乘是：

```text
一个乘积
→ 立即 reduction
```

basis conversion 是：

```text
多个宽乘积
→ 宽累加
→ 最后 reduction
```

---

# 十、寄存器大概怎么分配

对于四源 tower 的 digit，可以考虑：

```text
v0-v3:
4 个源输入向量

v4-v7:
4 个预处理后的 ui 向量

v8-v9:
128-bit accumulator 寄存器组

v10:
reduction 后的目标输出
```

具体需要几个物理寄存器，取决于：

* RVV 宽乘法如何表示 128-bit 结果；
* 使用 LMUL=1 还是 LMUL=2；
* 是否有专用 128-bit accumulator；
* 模 reduction 指令的接口。

如果使用标准 widening 语义，64-bit 输入的 128-bit 输出会占用更大的寄存器组，register pressure 会明显增加。

如果设计专门的隐藏宽累加器，例如：

```text
vmodacc128
```

则普通向量寄存器压力会小很多。

---

# 十一、循环应该怎么组织

一个直接但低效的方式是：

```cpp
for (target_tower) {
    for (coefficient_block) {
        重新读取 q0、q1、q2、q3
        计算 target
    }
}
```

问题是：

digit 0 有 10 个目标 tower，源数据会被读取 10 次。

更好的方式是：

```cpp
for (coefficient_block) {
    读取一次 q0、q1、q2、q3;

    计算 u0、u1、u2、u3;

    for (target_tower) {
        使用相同 u0-u3;
        计算一个目标 residue 向量;
        写到对应目标 tower;
    }
}
```

也就是：

```text
index block 外层
target modulus 内层
```

概念伪代码：

```cpp
for (k = 0; k < N; k += VL) {
    v0 = load(q0 + k);
    v1 = load(q1 + k);
    v2 = load(q2 + k);
    v3 = load(q3 + k);

    u0 = modmul_const(v0, inv0, q0);
    u1 = modmul_const(v1, inv1, q1);
    u2 = modmul_const(v2, inv2, q2);
    u3 = modmul_const(v3, inv3, q3);

    for (target : {q4,q5,q6,q7,q8,q9,p0,p1,p2,p3}) {
        acc = 0;
        acc += u0 * C[0][target];
        acc += u1 * C[1][target];
        acc += u2 * C[2][target];
        acc += u3 * C[3][target];

        out = reduce(acc, target.modulus);
        store(target.output + k, out);
    }
}
```

这正好符合你之前的思路：

> 连续读取每个数组的一段，分别放进寄存器；各寄存器的同一 lane 保持 coefficient 对齐；随后用多个寄存器共同完成跨 tower 运算。

---

# 十二、为什么原有四个 tower 不需要重新算

最终 digit 0 的完整表示需要：

```text
q0 q1 q2 q3 q4 q5 q6 q7 q8 q9 p0 p1 p2 p3
```

其中：

```text
q0 q1 q2 q3
```

已经存在。

但这里有个格式问题：

* 为 basis conversion，复制出来的源 towers 被 INTT 成了系数形式；
* 后续 evaluation-key MAC 需要 NTT 求值形式。

一个笨办法是：

```text
源 tower INTT
→ 做 basis conversion
→ 源 tower 再 NTT
```

OpenFHE 会避免这部分重复工作：

1. 保留原始 `EVALUATION` 形式的源 tower；
2. 使用一份源 tower 数据转成 `COEFFICIENT` 做 basis conversion；
3. 只对新生成的补集 towers 做 NTT；
4. 最终把原始 evaluation towers 和新生成的 evaluation towers 拼接起来。

因此，对 digit 0：

```text
原有 q0-q3:
直接复用原来的 NTT 数据

新生成 q4-q9、p0-p3:
系数形式算出后执行 NTT
```

OpenFHE 在组装完整 digit 时，也会在源 partition 位置复用原始 ciphertext tower，在其他位置填入 basis conversion 结果。

---

# 十三、三个 digit 分别要生成什么

当前分组：

```text
digit 0: q0 q1 q2 q3
digit 1: q4 q5 q6 q7
digit 2: q8 q9
```

完整 (QP) 有 14 个 tower。

## Digit 0

源 tower 数：

[
4
]

目标补集 tower 数：

[
14-4=10
]

每个目标 coefficient 需要四个源乘积。

---

## Digit 1

同样有四个源 tower：

[
4
]

需要生成：

[
10
]

个补集 tower。

---

## Digit 2

只有：

```text
q8 q9
```

源 tower 数：

[
2
]

需要生成：

[
14-2=12
]

个补集 tower。

每个目标 coefficient 只需要两个源乘积。

---

# 十四、ModUp 完成后的数据结构

原来三个 digit 的总数据量只是 5 MiB：

```text
digit 0: 4 towers = 2 MiB
digit 1: 4 towers = 2 MiB
digit 2: 2 towers = 1 MiB
```

ModUp 后，每个 digit 都有完整 14 个 tower：

```text
digit 0[14][65536]
digit 1[14][65536]
digit 2[14][65536]
```

一个完整 (QP)-digit 大小：

[
14\times65536\times8=7\text{ MiB}
]

三个 digit：

[
3\times7=21\text{ MiB}
]

所以 ModUp 会把逻辑数据从：

```text
5 MiB
```

扩展到：

```text
21 MiB
```

增加的不是新的消息内容，而是同一批 digit 在更多模数下的表示。

---

# 十五、这里有没有 index 位移

没有。

ModUp 始终保持：

```text
输入 coefficient k
→ 输出仍然是 coefficient k
```

它只是跨 tower 改变模数 basis：

```text
q0[k], q1[k], q2[k], q3[k]
→ q4[k], q5[k], ..., p3[k]
```

不存在：

```text
k → k+offset
```

也不存在 slot rotation。

因此 ModUp 不需要 automorphism。

唯一需要注意的是：

* INTT/NTT 内部会执行 butterfly，读取不同 stride 的 index；
* basis conversion 本身不改变 coefficient index。

---

# 十六、用一句话概括 ModUp

ModUp 可以概括成：

> 对每一批连续 coefficient，从 digit 内的多个源 tower 各加载一个向量；相同 lane 表示同一个 coefficient；用 CRT 常数做宽乘法累加，计算该 coefficient 在所有缺失 (q) 和 (p) 模数下的 residue；最后将新 tower 转回 NTT 形式。

完成 ModUp 后，三个 digit 都已经位于完整 (QP) basis。

下一步就非常规则了：

[
R_0\mathrel{+}=D_jB_j,\qquad
R_1\mathrel{+}=D_jA_j
]

也就是 **digit 与 evaluation key 的逐点模乘累加**。这部分比 ModUp 更适合直接映射到 RVV。


# 第四步：用 Evaluation Key 把 (s^2) 转成“常数项 + (s) 项”

现在我们已经完成了 ModUp。

原来有三个 digit：

[
D_0,\quad D_1,\quad D_2
]

每个 digit 都已经扩展到完整的 (QP) basis：

```text
D0[14][N]
D1[14][N]
D2[14][N]
```

这里的 14 来自：

[
T=L+K=10+4
]

也就是：

```text
q0 ... q9
p0 ... p3
```

接下来要做的事情是：

> 分别把每个 (D_j) 与对应的 evaluation-key 数据相乘，再累加成两个结果。

---

# 一、Evaluation Key 到底是什么

Raw Multiply 后，我们有：

[
e_2s^2
]

我们希望得到两个多项式：

[
R_0,\quad R_1
]

使得：

[
R_0+R_1s
]

能够代替：

[
e_2s^2
]

Evaluation key 就是提前生成的一组数据，里面编码了：

> 如何把与 (s^2) 相关的项转换成与 (1) 和 (s) 相关的两项。

对于每一个 digit (D_j)，evaluation key 保存一对多项式：

[
B_j,\quad A_j
]

在我们的例子中有三个 digit，因此有：

```text
digit 0 → B0, A0
digit 1 → B1, A1
digit 2 → B2, A2
```

每个 (A_j)、(B_j) 都是一个完整的 (QP)-DCRTPoly：

```text
Aj[14][65536]
Bj[14][65536]
```

OpenFHE 的 HYBRID evaluation key 确实以两组向量保存 (A_j) 和 (B_j)，向量长度等于 partition 数。

---

# 二、为什么一组 key 需要两个多项式

因为最终普通密文需要两个 component：

[
(c_0,c_1)
]

解密时组合成：

[
c_0+c_1s
]

所以 evaluation key 对每个 digit 都要产生两个贡献：

```text
一个贡献加到常数项
一个贡献加到 s 项
```

对于 digit (D_j)：

[
D_jB_j
]

贡献给常数项；

[
D_jA_j
]

贡献给 (s) 项。

三个 digit 全部处理完后：

[
R_0
===

D_0B_0+D_1B_1+D_2B_2
]

[
R_1
===

D_0A_0+D_1A_1+D_2A_2
]

这是最核心的两个公式。

---

# 三、Evaluation Key 为什么能完成 (s^2\rightarrow s)

忽略噪声、符号约定和模约简细节，可以把每对 evaluation-key 理解成满足近似关系：

[
B_j+A_js
\approx
P\cdot G_j\cdot s^2
]

其中：

* (P) 是辅助模数；
* (G_j) 是与第 (j) 个 digit 对应的分解权重；
* (A_j,B_j) 是提前生成的密钥多项式；
* 右边包含我们想转换的 (s^2)。

现在两边乘以 digit (D_j)：

[
D_jB_j+D_jA_js
\approx
P\cdot D_jG_j s^2
]

对所有 digit 求和：

[
\sum_j D_jB_j
+
\left(\sum_jD_jA_j\right)s
\approx
P\left(\sum_jD_jG_j\right)s^2
]

digit decomposition 和 evaluation key 的权重是配套设计的，因此：

[
\sum_jD_jG_j
]

可以恢复要处理的 (e_2)。

于是：

[
R_0+R_1s
\approx
P\cdot e_2s^2
]

后面再执行一次 ModDown，除掉或消除 (P) 的影响，就得到：

[
\frac{R_0}{P}+\frac{R_1}{P}s
\approx e_2s^2
]

所以整体思想是：

```text
evaluation-key MAC：
先得到 P 倍的转换结果

ModDown：
再去掉 P
```

---

# 四、实际计算不是大多项式乘法

现在 (D_j)、(A_j)、(B_j) 都位于 NTT 求值形式。

所以：

[
D_jB_j
]

不是系数卷积，而是逐 tower、逐 index 的乘法。

固定一个模数 tower (m)，例如 (q_5)。

再固定一个 NTT index (k)。

需要计算：

[
R_0^{(q_5)}[k]
==============

D_0^{(q_5)}[k]B_0^{(q_5)}[k]
+
D_1^{(q_5)}[k]B_1^{(q_5)}[k]
+
D_2^{(q_5)}[k]B_2^{(q_5)}[k]
\pmod {q_5}
]

同时：

[
R_1^{(q_5)}[k]
==============

D_0^{(q_5)}[k]A_0^{(q_5)}[k]
+
D_1^{(q_5)}[k]A_1^{(q_5)}[k]
+
D_2^{(q_5)}[k]A_2^{(q_5)}[k]
\pmod {q_5}
]

OpenFHE 的核心循环就是把每个 digit 分别乘 evaluation-key 的 (A/B)，并累加到两个结果中。

---

# 五、固定一个位置时，需要哪些输入

对于一个固定位置：

```text
tower = q5
index = k
```

需要读：

## 三个 digit

```text
D0[q5][k]
D1[q5][k]
D2[q5][k]
```

## 三个 B key

```text
B0[q5][k]
B1[q5][k]
B2[q5][k]
```

## 三个 A key

```text
A0[q5][k]
A1[q5][k]
A2[q5][k]
```

然后输出两个数：

```text
R0[q5][k]
R1[q5][k]
```

算术量是：

```text
R0：3 次乘法，2 次加法
R1：3 次乘法，2 次加法
```

合计：

```text
6 次模乘
4 次模加
```

或者使用融合模乘累加：

```text
6 次 modular MAC
```

---

# 六、为什么每个 digit 都要在 q5 下有值

现在就能再次看到 ModUp 的必要性。

处理 `q5 tower` 时，公式要求：

[
D_0^{(q_5)}
]

[
D_1^{(q_5)}
]

[
D_2^{(q_5)}
]

虽然原始分组中：

```text
q5 属于 digit 1
```

但最终的 `q5` 结果由三个 digit 共同贡献。

所以：

```text
D0 必须扩展出 q5 residue
D1 原本就有 q5 residue
D2 也必须扩展出 q5 residue
```

如果没有 ModUp，公式只能计算其中一项，无法得到完整的重线性化结果。

---

# 七、RVV 中如何对齐

仍然使用：

```text
VLEN = 256
SEW  = 64
```

每个向量处理 4 个连续 index。

固定一个 tower，例如 `q5`，加载：

```text
vD0 = D0[q5][k : k+3]
vD1 = D1[q5][k : k+3]
vD2 = D2[q5][k : k+3]
```

以及 key：

```text
vB0 = B0[q5][k : k+3]
vB1 = B1[q5][k : k+3]
vB2 = B2[q5][k : k+3]

vA0 = A0[q5][k : k+3]
vA1 = A1[q5][k : k+3]
vA2 = A2[q5][k : k+3]
```

寄存器对齐关系：

```text
                 lane 0    lane 1    lane 2    lane 3

vD0               k         k+1       k+2       k+3
vD1               k         k+1       k+2       k+3
vD2               k         k+1       k+2       k+3

vB0               k         k+1       k+2       k+3
vB1               k         k+1       k+2       k+3
vB2               k         k+1       k+2       k+3
```

所以 lane 0 只计算 index (k)：

[
D_0[k]B_0[k]+D_1[k]B_1[k]+D_2[k]B_2[k]
]

lane 1 只计算 index (k+1)。

没有 lane 交换，也没有 index 位移。

---

# 八、用普通 `vmodmul` 怎么实现

最直接的形式：

```cpp
t0 = vmodmul(vD0, vB0, q);
t1 = vmodmul(vD1, vB1, q);
t2 = vmodmul(vD2, vB2, q);

vR0 = vmodadd(t0, t1, q);
vR0 = vmodadd(vR0, t2, q);
```

对于 (R_1)：

```cpp
t0 = vmodmul(vD0, vA0, q);
t1 = vmodmul(vD1, vA1, q);
t2 = vmodmul(vD2, vA2, q);

vR1 = vmodadd(t0, t1, q);
vR1 = vmodadd(vR1, t2, q);
```

每个向量 block：

```text
6 条 vmodmul
4 条 vmodadd
```

一共 10 条模算术指令。

---

# 九、用 `vmodmac` 怎么实现

更自然的做法是：

```cpp
vR0 = 0;
vR0 = vmodmac(vR0, vD0, vB0, q);
vR0 = vmodmac(vR0, vD1, vB1, q);
vR0 = vmodmac(vR0, vD2, vB2, q);

vR1 = 0;
vR1 = vmodmac(vR1, vD0, vA0, q);
vR1 = vmodmac(vR1, vD1, vA1, q);
vR1 = vmodmac(vR1, vD2, vA2, q);
```

每个 block：

```text
6 条 vmodmac
```

比 10 条分离指令更紧凑。

---

# 十、最好不要每次 MAC 都立刻 reduction

假设每个 residue 和 key 元素都小于约 (2^{60})。

单个乘积：

[
<2^{120}
]

三个乘积之和：

[
<3\cdot2^{120}
]

需要大约 122 bit。

因此 128-bit accumulator 足够容纳三个乘积之和。

可以采用：

```text
先做三次 64×64→128 乘法累加
最后只做一次模约简
```

即：

```cpp
acc0_128 = D0 * B0;
acc0_128 += D1 * B1;
acc0_128 += D2 * B2;
R0 = reduce_mod(acc0_128, q);
```

同理：

```cpp
acc1_128 = D0 * A0;
acc1_128 += D1 * A1;
acc1_128 += D2 * A2;
R1 = reduce_mod(acc1_128, q);
```

与每次乘法都 reduction 相比：

```text
普通方式：
6 次乘法
6 次 reduction
4 次模加

宽累加方式：
6 次宽乘法累加
2 次 reduction
```

这样可以显著减少 reduction 次数。

---

# 十一、适合的自定义指令形式

可以设计为两阶段。

## 宽乘法累加

```text
vwmacc128 vacc, vs1, vs2
```

语义：

[
vacc_i\leftarrow vacc_i+vs1_i\cdot vs2_i
]

其中每个 `vacc` lane 是 128 bit。

## 最终模约简

```text
vmodred128 vd, vacc, modulus_context
```

语义：

[
vd_i\leftarrow vacc_i\bmod q
]

这样每个结果只 reduction 一次。

也可以做成隐式宽 accumulator：

```text
vmodmac.lazy
vmodred
```

`lazy` 表示暂时保留未完全约简的宽结果。

---

# 十二、循环顺序怎么安排

一种自然的循环是：

```cpp
for (tower = 0; tower < T; ++tower) {
    设置当前模数和 reduction 常量;

    for (k = 0; k < N; k += VL) {
        读取 D0、D1、D2;

        读取 B0、B1、B2;
        宽累加得到 R0;

        读取 A0、A1、A2;
        宽累加得到 R1;

        写回 R0、R1;
    }
}
```

也就是：

```text
tower 外层
index block 内层
digit 在寄存器计算中展开
```

这样做的好处是：

* 一个 tower 内模数不变；
* 所有 load/store 连续；
* accumulator 一直留在寄存器；
* 每个输出只写一次；
* 不需要反复读取旧的 (R_0,R_1)。

---

# 十三、为什么不推荐 digit 作为最外层

也可以写成：

```cpp
for (digit) {
    for (tower) {
        for (index) {
            R0 += D[digit] * B[digit];
        }
    }
}
```

但这会导致：

```text
处理 digit 0：
写一次部分 R0、R1

处理 digit 1：
重新读回 R0、R1，再累加，再写回

处理 digit 2：
再次读回和写回
```

输出 accumulator 会多次经过内存。

更好的方式是固定 `tower + index block`，一次读完三个 digit，在寄存器中完成全部累加。

---

# 十四、每个向量 block 的寄存器需求

一种实现可能需要：

```text
vD0, vD1, vD2       3 个 digit 数据寄存器

vK0, vK1, vK2       3 个 key 数据寄存器

vacc0               R0 的宽 accumulator
vacc1               R1 的宽 accumulator

vout0, vout1        reduction 后的输出
```

但不一定要同时保存所有 A 和 B。

可以这样复用 key 寄存器：

```text
先加载 B0/B1/B2
计算 R0

再复用同一组寄存器
加载 A0/A1/A2
计算 R1
```

这样可以降低 register pressure。

---

# 十五、数据读取量为什么很大

每个 digit 有一个完整 (QP)-DCRTPoly：

```text
7 MiB
```

三个 digit：

```text
21 MiB
```

Evaluation key 有六个 (QP)-DCRTPoly：

```text
B0 B1 B2
A0 A1 A2
```

每个 7 MiB：

[
6\times7=42\text{ MiB}
]

输出两个 (QP)-DCRTPoly：

[
2\times7=14\text{ MiB}
]

因此理想最低流量为：

[
21+42+14=77\text{ MiB}
]

其中最大部分是 evaluation key：

```text
42 MiB
```

所以这个 kernel 的一个关键问题是：

> 算力可能足够，但 evaluation key 能不能持续高速送进计算单元。

---

# 十六、完整算术数量

参数：

[
d=3
]

[
T=14
]

[
N=65536
]

每个：

```text
digit × tower × index
```

对 (R_0) 做一次乘法，对 (R_1) 再做一次乘法。

所以模乘数量：

[
M_{\text{keyMAC}}=2dTN
]

代入：

[
2\times3\times14\times65536
===========================

5,505,024
]

也就是：

```text
5,505,024 次标量乘法
```

如果每个乘积分别做加法，模加数量也是近似：

[
2dTN
]

但实际第一个 digit 可以作为 accumulator 初始化，所以严格的显式加法数可写成：

[
2(d-1)TN
]

即：

[
2\times2\times14\times65536
===========================

3,670,016
]

采用宽 MAC 时，更适合直接按：

```text
5,505,024 次宽乘法累加
1,835,008 次最终 reduction
```

来建模。

为什么最终 reduction 是：

[
2TN
]

因为每个 tower-index 最后只产生两个输出：

[
R_0,\quad R_1
]

所以：

[
2\times14\times65536
====================

1,835,008
]

---

# 十七、换算成 4-lane RVV 指令

每条向量指令处理 4 个 index。

向量 block 数：

[
\frac{TN}{4}
============

# \frac{14\times65536}{4}

229,376
]

每个 block 对两个输出、三个 digit，共 6 次 MAC：

[
6\times229,376
==============

1,376,256
]

所以需要：

```text
1,376,256 条向量宽 MAC 指令
```

最终 reduction：

每个 block 两个输出：

[
2\times229,376
==============

458,752
]

即：

```text
458,752 条向量 reduction 指令
```

假设 MAC 和 reduction 是分离指令，总算术指令约为：

[
1,376,256+458,752
=================

1,835,008
]

不包含 load/store 和循环控制。

---

# 十八、这一阶段不发生 index 位移

Evaluation-key MAC 是最规则的一类操作：

```text
D0[tower][k] 只乘 B0[tower][k]
D1[tower][k] 只乘 B1[tower][k]
D2[tower][k] 只乘 B2[tower][k]
```

不会出现：

```text
k 与 k+1 混合
```

也不会出现 automorphism。

因此它特别适合：

```text
unit-stride vector load
逐 lane 宽乘法累加
逐 lane modular reduction
unit-stride vector store
```

---

# 十九、这一阶段结束后得到了什么

计算完成后得到两个多项式：

[
R_0^{QP}
]

[
R_1^{QP}
]

数据形状：

```text
R0[14][65536]
R1[14][65536]
```

总数据量：

```text
14 MiB
```

但它们现在仍然位于：

[
QP
]

basis，而普通密文需要回到：

[
Q
]

basis。

并且它们近似携带了额外的 (P) 倍缩放。

所以下一步必须执行：

# ModDown

也就是：

> 利用 (p_0\sim p_3) 的 residue，把两个 (QP) 多项式转换回只包含 (q_0\sim q_9) 的两个 (Q) 多项式。

完成 ModDown 后，才能把结果分别加到：

[
e_0,\quad e_1
]

最终得到重新线性化后的二组件密文。


# 第四步：用 Evaluation Key 把 (s^2) 转成“常数项 + (s) 项”

现在我们已经完成了 ModUp。

原来有三个 digit：

[
D_0,\quad D_1,\quad D_2
]

每个 digit 都已经扩展到完整的 (QP) basis：

```text
D0[14][N]
D1[14][N]
D2[14][N]
```

这里的 14 来自：

[
T=L+K=10+4
]

也就是：

```text
q0 ... q9
p0 ... p3
```

接下来要做的事情是：

> 分别把每个 (D_j) 与对应的 evaluation-key 数据相乘，再累加成两个结果。

---

# 一、Evaluation Key 到底是什么

Raw Multiply 后，我们有：

[
e_2s^2
]

我们希望得到两个多项式：

[
R_0,\quad R_1
]

使得：

[
R_0+R_1s
]

能够代替：

[
e_2s^2
]

Evaluation key 就是提前生成的一组数据，里面编码了：

> 如何把与 (s^2) 相关的项转换成与 (1) 和 (s) 相关的两项。

对于每一个 digit (D_j)，evaluation key 保存一对多项式：

[
B_j,\quad A_j
]

在我们的例子中有三个 digit，因此有：

```text
digit 0 → B0, A0
digit 1 → B1, A1
digit 2 → B2, A2
```

每个 (A_j)、(B_j) 都是一个完整的 (QP)-DCRTPoly：

```text
Aj[14][65536]
Bj[14][65536]
```

OpenFHE 的 HYBRID evaluation key 确实以两组向量保存 (A_j) 和 (B_j)，向量长度等于 partition 数。

---

# 二、为什么一组 key 需要两个多项式

因为最终普通密文需要两个 component：

[
(c_0,c_1)
]

解密时组合成：

[
c_0+c_1s
]

所以 evaluation key 对每个 digit 都要产生两个贡献：

```text
一个贡献加到常数项
一个贡献加到 s 项
```

对于 digit (D_j)：

[
D_jB_j
]

贡献给常数项；

[
D_jA_j
]

贡献给 (s) 项。

三个 digit 全部处理完后：

[
R_0
===

D_0B_0+D_1B_1+D_2B_2
]

[
R_1
===

D_0A_0+D_1A_1+D_2A_2
]

这是最核心的两个公式。

---

# 三、Evaluation Key 为什么能完成 (s^2\rightarrow s)

忽略噪声、符号约定和模约简细节，可以把每对 evaluation-key 理解成满足近似关系：

[
B_j+A_js
\approx
P\cdot G_j\cdot s^2
]

其中：

* (P) 是辅助模数；
* (G_j) 是与第 (j) 个 digit 对应的分解权重；
* (A_j,B_j) 是提前生成的密钥多项式；
* 右边包含我们想转换的 (s^2)。

现在两边乘以 digit (D_j)：

[
D_jB_j+D_jA_js
\approx
P\cdot D_jG_j s^2
]

对所有 digit 求和：

[
\sum_j D_jB_j
+
\left(\sum_jD_jA_j\right)s
\approx
P\left(\sum_jD_jG_j\right)s^2
]

digit decomposition 和 evaluation key 的权重是配套设计的，因此：

[
\sum_jD_jG_j
]

可以恢复要处理的 (e_2)。

于是：

[
R_0+R_1s
\approx
P\cdot e_2s^2
]

后面再执行一次 ModDown，除掉或消除 (P) 的影响，就得到：

[
\frac{R_0}{P}+\frac{R_1}{P}s
\approx e_2s^2
]

所以整体思想是：

```text
evaluation-key MAC：
先得到 P 倍的转换结果

ModDown：
再去掉 P
```

---

# 四、实际计算不是大多项式乘法

现在 (D_j)、(A_j)、(B_j) 都位于 NTT 求值形式。

所以：

[
D_jB_j
]

不是系数卷积，而是逐 tower、逐 index 的乘法。

固定一个模数 tower (m)，例如 (q_5)。

再固定一个 NTT index (k)。

需要计算：

[
R_0^{(q_5)}[k]
==============

D_0^{(q_5)}[k]B_0^{(q_5)}[k]
+
D_1^{(q_5)}[k]B_1^{(q_5)}[k]
+
D_2^{(q_5)}[k]B_2^{(q_5)}[k]
\pmod {q_5}
]

同时：

[
R_1^{(q_5)}[k]
==============

D_0^{(q_5)}[k]A_0^{(q_5)}[k]
+
D_1^{(q_5)}[k]A_1^{(q_5)}[k]
+
D_2^{(q_5)}[k]A_2^{(q_5)}[k]
\pmod {q_5}
]

OpenFHE 的核心循环就是把每个 digit 分别乘 evaluation-key 的 (A/B)，并累加到两个结果中。

---

# 五、固定一个位置时，需要哪些输入

对于一个固定位置：

```text
tower = q5
index = k
```

需要读：

## 三个 digit

```text
D0[q5][k]
D1[q5][k]
D2[q5][k]
```

## 三个 B key

```text
B0[q5][k]
B1[q5][k]
B2[q5][k]
```

## 三个 A key

```text
A0[q5][k]
A1[q5][k]
A2[q5][k]
```

然后输出两个数：

```text
R0[q5][k]
R1[q5][k]
```

算术量是：

```text
R0：3 次乘法，2 次加法
R1：3 次乘法，2 次加法
```

合计：

```text
6 次模乘
4 次模加
```

或者使用融合模乘累加：

```text
6 次 modular MAC
```

---

# 六、为什么每个 digit 都要在 q5 下有值

现在就能再次看到 ModUp 的必要性。

处理 `q5 tower` 时，公式要求：

[
D_0^{(q_5)}
]

[
D_1^{(q_5)}
]

[
D_2^{(q_5)}
]

虽然原始分组中：

```text
q5 属于 digit 1
```

但最终的 `q5` 结果由三个 digit 共同贡献。

所以：

```text
D0 必须扩展出 q5 residue
D1 原本就有 q5 residue
D2 也必须扩展出 q5 residue
```

如果没有 ModUp，公式只能计算其中一项，无法得到完整的重线性化结果。

---

# 七、RVV 中如何对齐

仍然使用：

```text
VLEN = 256
SEW  = 64
```

每个向量处理 4 个连续 index。

固定一个 tower，例如 `q5`，加载：

```text
vD0 = D0[q5][k : k+3]
vD1 = D1[q5][k : k+3]
vD2 = D2[q5][k : k+3]
```

以及 key：

```text
vB0 = B0[q5][k : k+3]
vB1 = B1[q5][k : k+3]
vB2 = B2[q5][k : k+3]

vA0 = A0[q5][k : k+3]
vA1 = A1[q5][k : k+3]
vA2 = A2[q5][k : k+3]
```

寄存器对齐关系：

```text
                 lane 0    lane 1    lane 2    lane 3

vD0               k         k+1       k+2       k+3
vD1               k         k+1       k+2       k+3
vD2               k         k+1       k+2       k+3

vB0               k         k+1       k+2       k+3
vB1               k         k+1       k+2       k+3
vB2               k         k+1       k+2       k+3
```

所以 lane 0 只计算 index (k)：

[
D_0[k]B_0[k]+D_1[k]B_1[k]+D_2[k]B_2[k]
]

lane 1 只计算 index (k+1)。

没有 lane 交换，也没有 index 位移。

---

# 八、用普通 `vmodmul` 怎么实现

最直接的形式：

```cpp
t0 = vmodmul(vD0, vB0, q);
t1 = vmodmul(vD1, vB1, q);
t2 = vmodmul(vD2, vB2, q);

vR0 = vmodadd(t0, t1, q);
vR0 = vmodadd(vR0, t2, q);
```

对于 (R_1)：

```cpp
t0 = vmodmul(vD0, vA0, q);
t1 = vmodmul(vD1, vA1, q);
t2 = vmodmul(vD2, vA2, q);

vR1 = vmodadd(t0, t1, q);
vR1 = vmodadd(vR1, t2, q);
```

每个向量 block：

```text
6 条 vmodmul
4 条 vmodadd
```

一共 10 条模算术指令。

---

# 九、用 `vmodmac` 怎么实现

更自然的做法是：

```cpp
vR0 = 0;
vR0 = vmodmac(vR0, vD0, vB0, q);
vR0 = vmodmac(vR0, vD1, vB1, q);
vR0 = vmodmac(vR0, vD2, vB2, q);

vR1 = 0;
vR1 = vmodmac(vR1, vD0, vA0, q);
vR1 = vmodmac(vR1, vD1, vA1, q);
vR1 = vmodmac(vR1, vD2, vA2, q);
```

每个 block：

```text
6 条 vmodmac
```

比 10 条分离指令更紧凑。

---

# 十、最好不要每次 MAC 都立刻 reduction

假设每个 residue 和 key 元素都小于约 (2^{60})。

单个乘积：

[
<2^{120}
]

三个乘积之和：

[
<3\cdot2^{120}
]

需要大约 122 bit。

因此 128-bit accumulator 足够容纳三个乘积之和。

可以采用：

```text
先做三次 64×64→128 乘法累加
最后只做一次模约简
```

即：

```cpp
acc0_128 = D0 * B0;
acc0_128 += D1 * B1;
acc0_128 += D2 * B2;
R0 = reduce_mod(acc0_128, q);
```

同理：

```cpp
acc1_128 = D0 * A0;
acc1_128 += D1 * A1;
acc1_128 += D2 * A2;
R1 = reduce_mod(acc1_128, q);
```

与每次乘法都 reduction 相比：

```text
普通方式：
6 次乘法
6 次 reduction
4 次模加

宽累加方式：
6 次宽乘法累加
2 次 reduction
```

这样可以显著减少 reduction 次数。

---

# 十一、适合的自定义指令形式

可以设计为两阶段。

## 宽乘法累加

```text
vwmacc128 vacc, vs1, vs2
```

语义：

[
vacc_i\leftarrow vacc_i+vs1_i\cdot vs2_i
]

其中每个 `vacc` lane 是 128 bit。

## 最终模约简

```text
vmodred128 vd, vacc, modulus_context
```

语义：

[
vd_i\leftarrow vacc_i\bmod q
]

这样每个结果只 reduction 一次。

也可以做成隐式宽 accumulator：

```text
vmodmac.lazy
vmodred
```

`lazy` 表示暂时保留未完全约简的宽结果。

---

# 十二、循环顺序怎么安排

一种自然的循环是：

```cpp
for (tower = 0; tower < T; ++tower) {
    设置当前模数和 reduction 常量;

    for (k = 0; k < N; k += VL) {
        读取 D0、D1、D2;

        读取 B0、B1、B2;
        宽累加得到 R0;

        读取 A0、A1、A2;
        宽累加得到 R1;

        写回 R0、R1;
    }
}
```

也就是：

```text
tower 外层
index block 内层
digit 在寄存器计算中展开
```

这样做的好处是：

* 一个 tower 内模数不变；
* 所有 load/store 连续；
* accumulator 一直留在寄存器；
* 每个输出只写一次；
* 不需要反复读取旧的 (R_0,R_1)。

---

# 十三、为什么不推荐 digit 作为最外层

也可以写成：

```cpp
for (digit) {
    for (tower) {
        for (index) {
            R0 += D[digit] * B[digit];
        }
    }
}
```

但这会导致：

```text
处理 digit 0：
写一次部分 R0、R1

处理 digit 1：
重新读回 R0、R1，再累加，再写回

处理 digit 2：
再次读回和写回
```

输出 accumulator 会多次经过内存。

更好的方式是固定 `tower + index block`，一次读完三个 digit，在寄存器中完成全部累加。

---

# 十四、每个向量 block 的寄存器需求

一种实现可能需要：

```text
vD0, vD1, vD2       3 个 digit 数据寄存器

vK0, vK1, vK2       3 个 key 数据寄存器

vacc0               R0 的宽 accumulator
vacc1               R1 的宽 accumulator

vout0, vout1        reduction 后的输出
```

但不一定要同时保存所有 A 和 B。

可以这样复用 key 寄存器：

```text
先加载 B0/B1/B2
计算 R0

再复用同一组寄存器
加载 A0/A1/A2
计算 R1
```

这样可以降低 register pressure。

---

# 十五、数据读取量为什么很大

每个 digit 有一个完整 (QP)-DCRTPoly：

```text
7 MiB
```

三个 digit：

```text
21 MiB
```

Evaluation key 有六个 (QP)-DCRTPoly：

```text
B0 B1 B2
A0 A1 A2
```

每个 7 MiB：

[
6\times7=42\text{ MiB}
]

输出两个 (QP)-DCRTPoly：

[
2\times7=14\text{ MiB}
]

因此理想最低流量为：

[
21+42+14=77\text{ MiB}
]

其中最大部分是 evaluation key：

```text
42 MiB
```

所以这个 kernel 的一个关键问题是：

> 算力可能足够，但 evaluation key 能不能持续高速送进计算单元。

---

# 十六、完整算术数量

参数：

[
d=3
]

[
T=14
]

[
N=65536
]

每个：

```text
digit × tower × index
```

对 (R_0) 做一次乘法，对 (R_1) 再做一次乘法。

所以模乘数量：

[
M_{\text{keyMAC}}=2dTN
]

代入：

[
2\times3\times14\times65536
===========================

5,505,024
]

也就是：

```text
5,505,024 次标量乘法
```

如果每个乘积分别做加法，模加数量也是近似：

[
2dTN
]

但实际第一个 digit 可以作为 accumulator 初始化，所以严格的显式加法数可写成：

[
2(d-1)TN
]

即：

[
2\times2\times14\times65536
===========================

3,670,016
]

采用宽 MAC 时，更适合直接按：

```text
5,505,024 次宽乘法累加
1,835,008 次最终 reduction
```

来建模。

为什么最终 reduction 是：

[
2TN
]

因为每个 tower-index 最后只产生两个输出：

[
R_0,\quad R_1
]

所以：

[
2\times14\times65536
====================

1,835,008
]

---

# 十七、换算成 4-lane RVV 指令

每条向量指令处理 4 个 index。

向量 block 数：

[
\frac{TN}{4}
============

# \frac{14\times65536}{4}

229,376
]

每个 block 对两个输出、三个 digit，共 6 次 MAC：

[
6\times229,376
==============

1,376,256
]

所以需要：

```text
1,376,256 条向量宽 MAC 指令
```

最终 reduction：

每个 block 两个输出：

[
2\times229,376
==============

458,752
]

即：

```text
458,752 条向量 reduction 指令
```

假设 MAC 和 reduction 是分离指令，总算术指令约为：

[
1,376,256+458,752
=================

1,835,008
]

不包含 load/store 和循环控制。

---

# 十八、这一阶段不发生 index 位移

Evaluation-key MAC 是最规则的一类操作：

```text
D0[tower][k] 只乘 B0[tower][k]
D1[tower][k] 只乘 B1[tower][k]
D2[tower][k] 只乘 B2[tower][k]
```

不会出现：

```text
k 与 k+1 混合
```

也不会出现 automorphism。

因此它特别适合：

```text
unit-stride vector load
逐 lane 宽乘法累加
逐 lane modular reduction
unit-stride vector store
```

---

# 十九、这一阶段结束后得到了什么

计算完成后得到两个多项式：

[
R_0^{QP}
]

[
R_1^{QP}
]

数据形状：

```text
R0[14][65536]
R1[14][65536]
```

总数据量：

```text
14 MiB
```

但它们现在仍然位于：

[
QP
]

basis，而普通密文需要回到：

[
Q
]

basis。

并且它们近似携带了额外的 (P) 倍缩放。

所以下一步必须执行：

# ModDown

也就是：

> 利用 (p_0\sim p_3) 的 residue，把两个 (QP) 多项式转换回只包含 (q_0\sim q_9) 的两个 (Q) 多项式。

完成 ModDown 后，才能把结果分别加到：

[
e_0,\quad e_1
]

最终得到重新线性化后的二组件密文。


# 第六步：Rescale——把 scale 从 (\Delta^2) 降回正常范围

到上一阶段，重线性化已经完成。

当前密文重新变成两个 component：

[
(c_0',c_1')
]

并且满足：

[
c_0'+c_1's
]

对应两个输入密文的乘积。

但现在还有两个问题：

1. scale 变大了；
2. 乘法结果占用的数值范围变大了。

Rescale 就是同时处理这两个问题。

---

# 一、先理解 CKKS 的 scale

CKKS 要加密实数或复数，但底层多项式系数必须是整数。

因此编码时，会先乘一个较大的缩放因子：

[
\Delta
]

例如想编码：

[
z=1.25
]

假设：

[
\Delta=2^{40}
]

编码后实际保存的整数近似为：

[
\widetilde z
============

\operatorname{round}(1.25\Delta)
]

解码时再除以 (\Delta)：

[
z\approx\frac{\widetilde z}{\Delta}
]

所以 scale 可以理解为：

> 底层整数与真实近似数值之间的换算比例。

---

# 二、两个密文相乘后 scale 为什么平方

假设两个输入分别编码：

[
\widetilde x\approx x\Delta
]

[
\widetilde y\approx y\Delta
]

相乘后：

[
\widetilde x\widetilde y
\approx
xy\Delta^2
]

因此乘法结果的 scale 变成：

[
\Delta_{\text{out}}
===================

\Delta_x\Delta_y
]

如果两个输入 scale 都是 (\Delta)，那么：

[
\Delta_{\text{out}}=\Delta^2
]

例如：

[
\Delta=2^{40}
]

乘法以后：

[
\Delta^2=2^{80}
]

如果不处理，连续再乘一次会变成：

[
2^{160}
]

数值很快就会超出当前模数链能够容纳的范围。

---

# 三、Rescale 的目标是什么

Rescale 希望把乘法结果整体除以一个接近 (\Delta) 的模数，例如最后一个 tower 的模数：

[
q_{\text{last}}
]

于是新 scale 为：

[
\Delta'
=======

\frac{\Delta^2}{q_{\text{last}}}
]

如果参数选择时：

[
q_{\text{last}}\approx\Delta
]

那么：

[
\Delta'
\approx\Delta
]

例如：

[
\Delta=2^{40}
]

并且：

[
q_{\text{last}}\approx2^{40}
]

则：

[
\frac{2^{80}}{2^{40}}
=====================

2^{40}
]

因此 scale 大致回到了原来的水平。

---

# 四、Rescale 同时会丢掉一个 tower

假设重线性化之后，当前 (Q) basis 是：

```text
q0 q1 q2 q3 q4 q5 q6 q7 q8 q9
```

一共有：

[
L=10
]

个 tower。

Rescale 使用最后一个模数：

[
q_9
]

作为除数。

完成后，新的 basis 是：

```text
q0 q1 q2 q3 q4 q5 q6 q7 q8
```

所以：

[
L:10\rightarrow9
]

新的密文模数为：

[
Q'=\frac{Q}{q_9}
]

因此 Rescale 同时完成了两件事：

```text
数值层面：
密文系数近似除以 q9

RNS 表示层面：
删除 q9 tower
```

这也意味着 modulus chain 被消耗了一层。

---

# 五、为什么不能直接删除 (q_9) tower

这个问题与之前 ModDown 中“为什么不能直接删除 (P)-towers”非常相似。

假设一个底层整数是：

[
x
]

它在 RNS 中保存为：

[
x\bmod q_0,\ldots,x\bmod q_9
]

我们想得到：

[
y\approx\frac{x}{q_9}
]

直接删除 `q9 tower`，剩余的仍然是：

[
x\bmod q_0,\ldots,x\bmod q_8
]

它们表示的是原来的 (x)，而不是：

[
x/q_9
]

所以必须先利用 `q9 tower` 中的 residue，计算除以 (q_9) 后在其他模数下应该是什么值。

---

# 六、用一个小整数例子理解 Rescale

假设：

[
q_{\text{last}}=10
]

中间整数为：

[
x=237
]

希望近似计算：

[
\frac{237}{10}=23.7
]

四舍五入得到：

[
24
]

---

## 1. 取最后模数下的 residue

普通余数是：

[
237\bmod10=7
]

但在近似取整中，经常使用中心化 residue。

因为：

[
7\equiv-3\pmod {10}
]

而 (-3) 离零更近，所以把它视为中心化余数：

[
r=-3
]

于是：

[
x-r=237-(-3)=240
]

再除以 10：

[
240/10=24
]

这就实现了：

[
\operatorname{round}(237/10)
]

所以 Rescale 的抽象含义是：

[
y=
\frac{x-r}{q_{\text{last}}}
]

其中 (r) 是由最后一个 tower 给出的中心化余数。

实际 OpenFHE 使用预计算常数和模转换实现这一过程，不会真的构造大整数 (x)。

---

# 七、在 RNS 中怎么完成这个除法

当前有：

[
x_i=x\bmod q_i
]

以及最后一个 tower：

[
x_{\text{last}}=x\bmod q_9
]

对于每个剩余模数 (q_i)，要计算：

[
y_i
\approx
(x_i-r_i),q_9^{-1}
\bmod q_i
]

其中：

* (r_i)：最后 tower 所表示的中心化余数，转换到 (q_i) 下的结果；
* (q_9^{-1}\bmod q_i)：预计算的模逆元。

这和 ModDown 的结构非常相似：

[
\text{原始 residue}
-----------------

\text{除数 basis 提供的修正项}
]

然后乘：

[
\text{除数}^{-1}\bmod q_i
]

区别是：

```text
ModDown：
除数是整个 P = p0p1p2p3

Rescale：
除数通常只是最后一个 q tower，例如 q9
```

因此可以把 Rescale 理解成：

> 一个只有单个源模数的特殊 ModDown。

---

# 八、当前输入数据结构

重线性化后：

```text
c0'[10][N]
c1'[10][N]
```

每个 component 都有：

```text
q0 q1 q2 q3 q4 q5 q6 q7 q8 q9
```

Rescale 后：

```text
c0''[9][N]
c1''[9][N]
```

只剩：

```text
q0 q1 q2 q3 q4 q5 q6 q7 q8
```

当前参数：

[
N=65536
]

所以：

```text
Rescale 前：
2 × 10 × 65536 个 residue
= 10 MiB

Rescale 后：
2 × 9 × 65536 个 residue
= 9 MiB
```

---

# 九、第一阶段：最后一个 tower 做 INTT

当前密文一般位于 NTT evaluation 形式。

所以 `q9 tower` 中的相同 index 是 NTT 求值点，不是原始 coefficient。

要利用 `q9` residue 作为除法余数，必须先把最后 tower 转成系数形式。

对两个 component：

```text
c0' 的 q9 tower：INTT
c1' 的 q9 tower：INTT
```

因此一共需要：

[
2
]

个长度为 (N) 的 INTT。

OpenFHE 的 `DropLastElementAndScale` 路径也是先将最后一个 tower 转回 coefficient 格式，再用它生成其余 tower 所需的修正项。

---

# 十、第二阶段：把 q9 residue 转换到其他模数

固定一个 coefficient 位置 (k)。

从最后 tower 取出：

[
r=c^{(q_9)}[k]
]

现在需要知道这个余数在：

[
q_0,q_1,\ldots,q_8
]

下分别是什么值。

由于只有一个源 tower，这比一般 CRT basis conversion 简单。

对于每个目标 (q_i)，需要做类似：

[
r_i=\operatorname{SwitchModulus}(r,q_9\rightarrow q_i)
]

这个转换不仅是简单的：

[
r\bmod q_i
]

还必须正确处理中心化表示，例如把接近 (q_9) 的 residue 解释成负数。

例如：

[
r=q_9-3
]

应该解释为：

[
-3
]

转换到 (q_i) 后应是：

[
q_i-3
]

而不是直接把 (q_9-3) 对 (q_i) 取模。

---

# 十一、为什么每个剩余 tower 都需要一个修正数组

对于 component (c_0')，需要生成：

```text
correction_q0[N]
correction_q1[N]
...
correction_q8[N]
```

这些数组表示：

> `q9 tower` 中的中心化余数，在每个剩余 (q_i) 下的表示。

同样，对 (c_1') 也要生成一套。

所以一共有：

[
2(L-1)
]

个 correction tower。

当前：

[
2\times9=18
]

个 correction tower。

---

# 十二、第三阶段：修正数组做 NTT

刚才的 modulus switch 在 coefficient 形式下进行，因此生成的 correction tower 也是 coefficient 格式。

但原来的 `q0～q8` towers 仍然处于 evaluation 格式。

因此 correction tower 必须做正向 NTT。

每个 component 有 9 个剩余 tower：

[
L-1=9
]

两个 component：

[
2(L-1)=18
]

所以需要：

```text
18 个长度 N 的正向 NTT
```

---

# 十三、第四阶段：逐点完成缩放

现在固定一个剩余 tower，例如 (q_5)。

有：

```text
原始密文 tower：
c[q5][index]

由 q9 生成的修正 tower：
correction[q5][index]
```

然后逐 index 计算。

概念公式是：

[
c_{\text{new}}^{(q_5)}[k]
=========================

\left(
c_{\text{old}}^{(q_5)}[k]
-------------------------

correction^{(q_5)}[k]
\right)
q_9^{-1}
\bmod q_5
]

OpenFHE 的具体实现会把部分乘法和修正合并进预计算常数中，所以源码形式可能表现为两个常数乘积再相加，而不是字面上的“先减再乘逆元”。但它实现的是同一类 scale-and-round 操作。

---

# 十四、RVV 中如何计算

固定 `q5 tower`，一次处理 4 个连续 NTT index：

```text
vOld  = c_old[q5][k : k+3]
vCorr = correction[q5][k : k+3]
```

最直观的实现是：

```text
vTemp = vmodsub(vOld, vCorr, q5)
vNew  = vmodmul_const(vTemp, q9InvModq5, q5)
```

然后写回：

```text
c_new[q5][k : k+3]
```

所有 lane 对齐：

```text
lane 0：index k
lane 1：index k+1
lane 2：index k+2
lane 3：index k+3
```

没有 automorphism，也没有 index 置换。

---

# 十五、OpenFHE 实现为什么看起来可能不是减法

OpenFHE 的实现通常使用预计算常数把公式变形。

一种常见形式可抽象成：

[
c_{\text{new},i}
================

c_{\text{old},i}C_{1,i}
+
\operatorname{NTT}(\operatorname{SwitchModulus}(c_{\text{last}}))C_{2,i}
\bmod q_i
]

其中：

* (C_{1,i}) 包含 (q_{\text{last}}^{-1}\bmod q_i)；
* (C_{2,i}) 同时包含符号、舍入修正和模逆；
* `SwitchModulus` 负责把最后 tower 的系数转换到 (q_i)。

所以从指令层面可能看到：

```text
一次 current-tower 常数模乘
一次 correction-tower 常数模乘
一次模加
```

而不是：

```text
一次模减
一次常数模乘
```

两者是公式变形后的不同实现方式。

硬件建模时，应以实际 OpenFHE 数据流为准：

```text
current tower × constant A
+
converted-last-tower × constant B
mod qi
```

---

# 十六、Rescale 的每个 component 流程

对一个 component：

```text
输入：
q0 q1 q2 q3 q4 q5 q6 q7 q8 q9
全部为 NTT format
```

执行：

```text
1. 复制或读取 q9 tower

2. q9 tower 做 INTT
   得到 coefficient residues

3. 对每个 q0～q8：
   把 q9 coefficient residue switch 到 qi

4. 每个新 correction tower 做 NTT

5. 对每个 q0～q8：
   原始 tower 与 correction tower
   乘相应预计算常数并组合

6. 删除 q9 tower
```

输出：

```text
q0 q1 q2 q3 q4 q5 q6 q7 q8
全部仍为 NTT format
```

两个 component 分别执行同样的过程。

---

# 十七、Rescale 中 index 是否移动

需要分阶段判断。

## Modulus switching 阶段

```text
q9 coefficient k
→ qi coefficient k
```

index 不变。

## 最终逐点组合阶段

```text
old qi index k
和
correction qi index k
```

index 不变。

## INTT/NTT 阶段

butterfly 会组合不同位置：

[
k
\quad\text{和}\quad
k+\text{stride}
]

但这是 NTT 内部的数据访问，不是 automorphism。

所以 Rescale 本身不需要 slot rotation 或 automorphism。

---

# 十八、Rescale 和重线性化是两件不同的事

这两个步骤经常一起出现，但目的不同。

## Relinearization

处理：

[
s^2
]

目标：

```text
3 components → 2 components
```

数据变化：

```text
(e0,e1,e2)
→
(c0,c1)
```

## Rescale

处理：

[
\Delta^2
]

目标：

```text
scale 降低
modulus chain 消耗一层
```

数据变化：

```text
10 Q towers → 9 Q towers
```

因此：

```text
Relinearization 改 component 数
Rescale 改 tower 数和 scale
```

这两个维度不能混淆。

---

# 十九、执行顺序

典型乘法流程为：

```text
输入：
ctA = (a0,a1)
ctB = (b0,b1)

        ↓ Raw Multiply

(e0,e1,e2)
scale = Δ²
10 Q towers

        ↓ Relinearization

(c0',c1')
scale 仍为 Δ²
10 Q towers

        ↓ Rescale

(c0'',c1'')
scale ≈ Δ
9 Q towers
```

所以重线性化不会自动把 scale 降下来。

Rescale 也不会负责消除 (s^2)。

---

# 二十、当前基线下的计算规模

Rescale 前：

[
L=10
]

Rescale 后：

[
L'=9
]

有两个 component。

---

## 1. INTT 数量

每个 component 的最后 tower 做一次：

[
2
]

次 INTT。

---

## 2. 正向 NTT 数量

每个 component 为剩余 9 个 tower 生成 correction：

[
2\times9=18
]

次 NTT。

---

## 3. 总 tower transform 数

[
2+18=20
]

所以一次双 component Rescale 包含：

```text
2 个 INTT
18 个 NTT
总计 20 个长度 N 的 transform
```

---

## 4. 最终逐点组合数量

共有：

[
2(L-1)N
]

个输出 residue。

代入：

[
2\times9\times65536
===================

1,179,648
]

所以最终组合阶段处理：

```text
1,179,648 个标量 residue
```

---

## 5. 按 OpenFHE 常数乘加数据流计数

每个输出 residue 大致需要：

```text
current tower × constant A
correction tower × constant B
两者模加
```

所以：

### 常数模乘

[
2\times1,179,648
================

2,359,296
]

### 模加

[
1,179,648
]

这与前面性能模型中的 Rescale 数字一致。

---

# 二十一、4-lane RVV 指令数量

每条向量处理 4 个 residue。

向量 block 数：

[
\frac{1,179,648}{4}
===================

294,912
]

每个 block 使用：

```text
2 条常数 vmodmul
1 条 vmodadd
```

因此：

### 向量常数模乘

[
2\times294,912
==============

589,824
]

### 向量模加

[
294,912
]

合计：

[
884,736
]

条向量模算术指令。

这还不包括 20 个 NTT/INTT 的 butterfly 指令。

---

# 二十二、能否融合成一条指令

可以考虑设计：

```text
vmodscale vd, va, vb, context
```

语义类似：

[
vd_i=
va_iC_1+vb_iC_2\bmod q
]

其中：

* `va`：当前 Q tower；
* `vb`：由最后 tower 转换并 NTT 后的 correction；
* (C_1,C_2,q)：来自当前 modulus context。

这样每个向量 block 可以从：

```text
2 次模乘 + 1 次模加
```

压缩成：

```text
1 次融合 scale 指令
```

不过需要判断该操作是否足够通用。

因为它本质上仍然是：

[
aC_1+bC_2\bmod q
]

更通用的指令可能是：

```text
vmodlincomb
```

即“两项常数乘线性组合”。

这不仅能服务 Rescale，也可能服务某些 basis conversion 和 modulus switching kernel。

---

# 二十三、Rescale 对硬件的主要压力

Rescale 的逐点组合并不复杂。

真正的主要成本仍然是：

```text
20 个长度 N 的 NTT/INTT
```

对于：

[
N=65536
]

一个 radix-2 NTT 有：

[
\log_2N=16
]

个 stage。

每个 transform 有：

[
\frac N2\log_2N
===============

# 32768\times16

524,288
]

个 butterfly。

20 个 transform：

[
20\times524,288
===============

10,485,760
]

个 butterfly。

因此即使最终逐点 scale kernel只有约 118 万个 residue，NTT butterfly 数仍超过 1000 万。

这说明：

> Rescale 的主要加速价值通常来自 NTT/INTT 引擎和 tower-local scratchpad，而不只是增加一条专用 Rescale 指令。

---

# 二十四、完整 EvalMult 到这里结束

现在可以把整个乘法链完整串起来：

```text
两个二组件 CKKS 密文
每个 scale ≈ Δ
每个有 L 个 Q towers
        │
        ▼
Raw Multiply
        │
        ├─ e0 = a0b0
        ├─ e1 = a0b1 + a1b0
        └─ e2 = a1b1
        │
        ▼
三组件密文
scale ≈ Δ²
        │
        ▼
HYBRID Relinearization
        │
        ├─ e2 分成 digits
        ├─ 每个 digit ModUp 到 QP
        ├─ 与 evaluation key A/B 乘累加
        ├─ ModDown 回 Q
        └─ 加入 e0、e1
        │
        ▼
二组件密文
scale 仍约为 Δ²
仍有 L 个 Q towers
        │
        ▼
Rescale
        │
        ├─ 利用最后 q tower 近似除法
        ├─ scale 除以 q_last
        └─ 删除最后一个 tower
        │
        ▼
最终二组件密文
scale ≈ Δ
tower 数 L → L-1
```

最终结果为：

```text
component 数：
3 → 2

tower 数：
10 → 9

scale：
Δ² → 约 Δ
```

到这里，一次包含 **Raw Multiply、HYBRID Relinearization 和 Rescale** 的 CKKS `EvalMult` 数据流程就完整结束了。
