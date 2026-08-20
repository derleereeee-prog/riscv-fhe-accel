# automorph RVV 实现内部机制分析

## 用到了哪些 RVV 特性

### 1. 内存读写：索引式 gather/scatter

代码里用的是两种非连续内存访问：

**`vloxei64.v` — 索引式 gather load**
```c
v_col = vloxei64(src, v_src_offs)
// 含义：v_col[i] = *(uint64_t*)(src + v_src_offs[i])
```
你在读一个"矩阵列"。这个列在内存里**不连续**——元素间隔 `C * 8` 字节（行步长）。
`v_src_offs` 里存的是 8 个字节偏移，一次指令把 8 个分散的地址读进向量寄存器。

**`vsoxei64.v` — 索引式 scatter store**
```c
vsoxei64(dst, v_dst_offs, v_perm)
// 含义：*(uint64_t*)(dst + v_dst_offs[i]) = v_perm[i]
```
你在写目标列，同样是 8 个分散地址。**这是 cache 的主要压力点**——scatter 写几乎没有空间局部性，每次都可能打到不同 cache line。

---

### 2. 寄存器使用：m1 单组配置

```c
size_t vl = __riscv_vsetvl_e64m1(AUTOMORPH_R); // vl = 8
```

用的是 `m1`（LMUL=1），即每个向量变量占 **1 个物理向量寄存器**。
在 VLEN=512 + SEW=64 的配置下：

```
512 bit / 64 bit = 8 个元素 / 寄存器
```

每次循环用到的寄存器：

| 变量 | 内容 | 生命周期 |
|------|------|----------|
| `v_strides` | 行字节步长 `[0, C*8, 2C*8, ...]` | 循环外加载，全程复用 |
| `v_src_offs` | gather 源地址偏移 | 每列新算 |
| `v_col` | gather 读入的 8 个元素 | 每列 |
| `v_idx` | 行置换索引（来自预计算表） | 每列 |
| `v_perm` | vrgather 重排结果 | 每列 |
| `v_dst_offs` | scatter 目标地址偏移 | 每列 |

共 6 个 `vuint64m1_t`，RVV 有 32 个向量寄存器，用量很低，无寄存器压力。

---

### 3. 向量内部重排：`vrgather.vv`

```c
v_perm = vrgather(v_col, v_idx)
// 含义：v_perm[i] = v_col[v_idx[i]]
```

这是**行置换**的核心。把同一列的 8 个元素按 `k` 定义的置换打乱顺序，再写到目标位置。

**为什么要逆置换索引？**
- automorphism 的定义是"把 src[i] 写到 dst[σ(i)]"（scatter 语义）
- `vrgather` 的语义是"dst[d] = src[idx[d]]"（gather 语义）
- 要把 scatter 转成 gather，需要用 σ 的逆：`idx[d] = σ⁻¹(d)`
- 这就是 `inv_idx_table` 的作用

对于 R=8 的情况，σ(i) = (i·k) mod 8，由于 k 是奇数，k² ≡ 1 (mod 8)，所以 σ=σ⁻¹，正好是自逆置换，逆置换和正置换相同。

---

### 4. Cache 行为分析

| 访问模式 | 指令 | Cache 行为 |
|----------|------|-----------|
| 读步长表（循环外） | `vle64`，顺序 8×8B | 一次 cache line 命中，全程复用 |
| 读列（循环内） | `vloxei64`，跨 `C*8` 字节 | N=4096 时间隔 512B，8 次 L1 命中；N 大时跨 L1 |
| 读 inv_idx_table | `vle64`，连续 64B | 每次 1 cache line |
| 行重排 | `vrgather`，寄存器内操作 | 无内存访问 |
| 写目标列 | `vsoxei64`，随 k 散落各列 | **主要瓶颈**，k 大时随机写 |

---

### 5. 大 N 下的性能下降原因

| N | 数组大小 | 列步长 | 结论 |
|---|----------|--------|------|
| 4096 | 32 KB ≈ L1 | 512×8=4096 B | 整个数组在 L1，所有 k 都快（~32×）|
| 8192 | 64 KB > L1 | 8 KB | k 小时局部性好，k 大时 scatter 打 L2 |
| 16384 | 128 KB | 16 KB | 随机 k（31, 257）落到 3–18× |
| 32768 | 256 KB | 32 KB | 最差情况约 3× |

根本原因：`vsoxei64` 的写目标是 `colmap[j] = (j*k) % C`。当 k 接近随机值时，相邻 j 对应的目标列彼此相距很远，形成随机写模式，cache line 被频繁驱逐。

---

## stride 版本 vs 索引版本

| 特性 | indexed（当前）| strided（新版） |
|------|--------------|----------------|
| load 指令 | `vloxei64`（需要偏移向量） | `vlse64`（stride 参数） |
| store 指令 | `vsoxei64`（需要偏移向量） | `vsse64`（stride 参数） |
| 额外向量寄存器 | `v_strides`、`v_src_offs`、`v_dst_offs` | 不需要 |
| 预计算表 | `stride_offsets[R]` | 不需要 |
| gem5 bug | 无 | N=4096 时 stride=4096B=page_size，已知 gem5 bug |
| 硬件优化潜力 | 低（全随机地址） | 高（规则步长，硬件可预取）|
