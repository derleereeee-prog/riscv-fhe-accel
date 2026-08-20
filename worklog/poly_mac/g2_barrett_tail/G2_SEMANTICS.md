# G2 Barrett Tail 语义

最后更新：2026-07-23

## 1. 数学语义

给定 `lo_ab` 和 `qest`，G2 完成：

```text
r0 = lo_ab - qest * q                 (mod 2^64 low word)
r1 = r0 >= q ? r0 - q : r0
r2 = r1 >= q ? r1 - q : r1
return r2
```

这里 `qest` 是前半段 generalized Barrett 根据 `a*b`、`mu` 和 shift 参数得到的商估计。G2 不重新计算 `lo_ab` 或 `qest`。

对于当前 Barrett bound，最多两次 conditional subtraction 足以得到 `[0,q)` residue；scalar oracle 使用与现有 RVV/Scalar Barrett 相同的无分支等价语义。

## 2. FastKS 映射

```text
lo_ab = low(cj * a_or_b)
qest  = BarrettQuotient(cj * a_or_b, mu)
G2    = lo_ab - qest*q + correction
```

FastKS 的 G2 输入是两个 vector intermediate，`q` 为 tower-constant state。

## 3. ModDown 映射

```text
diff  = src - switched + borrow*q
lo_ab = low(diff * pinv)
qest  = BarrettQuotient(diff * pinv, mu)
G2    = lo_ab - qest*q + correction
```

ModDown 的 `pinv` 是 scalar，G2 只接收 reduction 尾段的 vector intermediates；因此它不改变 ModDown 的 diff/borrow 前处理。

## 4. Modulus 参数

G2 本身只消费 `q`，不消费 `mu` 或 shift。`mu/shift` 由软件前半段计算；这使 G2 对 50/51/60-bit modulus 使用统一 residue semantics。

G2 不允许：

- 对 60-bit modulus 使用特殊硬编码结果；
- 假设 `q < 2^50`；
- 改变 mask/tail 元素；
- 改变输入 `lo_ab/qest` 的 bit pattern。

## 5. RVV 原型语义

暂定形式：

```text
vbarrett.tail vd, vs1, vs2, vm
```

```text
vd[i] = G2(vs1[i], vs2[i], q_state)  if element i active
vd[i] = old(vd[i])                  if masked-off undisturbed
```

`vl`、`vtype`、`vm`、tail policy 沿用当前 RVV 语义。`q_state` 必须在该指令前配置并具有程序顺序保证。

## 6. 必须验证的边界

- `q` 的 50/51/60-bit bit-length；
- `qest*q` 的 128-bit intermediate 低 64 位；
- `r0` 发生 unsigned wraparound 的情况；
- 一次 correction、两次 correction 和无需 correction；
- mask-off、tail-off、`vl=0`；
- FastKS 两路 product 与 ModDown vector×scalar 的输入路径。
