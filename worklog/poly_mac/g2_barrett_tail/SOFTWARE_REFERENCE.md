# G2 软件 reference 与 correctness 方案

最后更新：2026-07-23

## 1. 代码

- [g2_reference.h](software/g2_reference.h)
- [g2_reference.c](software/g2_reference.c)
- [test_g2_reference.c](software/test_g2_reference.c)

reference 分为两层：

1. `g2_barrett_tail()`：只执行 G2 尾段；
2. `g2_barrett_intermediates()`：用 scalar `__uint128_t` 生成现有 Barrett 的 `lo_ab/qest`，再调用 G2。

## 2. correctness oracle

每个测试样例同时计算：

```text
want = (__uint128_t)a * b % q
got  = g2_barrett_intermediates(a, b, params)
```

并分别验证：

- G2 输出等于完整 Barrett reference；
- 完整 Barrett reference 等于真实 `% q`；
- G2 tail 直接输入人工构造的 `lo_ab/qest` 时，输出满足两次 correction 语义。

## 3. 测试矩阵

| 类别 | 内容 |
|---|---|
| bit width | 50、51、60 bit synthetic q |
| real moduli | 当前 FastKS Q/P modulus |
| values | 0、1、q-1、随机值、乘积高位非零值 |
| samples | 每个 q 100,000 个 deterministic random pairs |
| tail | `lo_ab/qest` 直接测试 correction 边界 |

当前只验证 scalar semantics，不声称已验证 RVV instruction 或 RTL。

## 4. 当前运行结果

命令：

```bash
gcc -std=c11 -O2 -Wall -Wextra -Werror \
  g2_reference.c test_g2_reference.c -o /tmp/g2_reference_test
/tmp/g2_reference_test
```

结果：6 个 modulus 全部 `PASS`，包括 bit-length 50、51、60 的 synthetic modulus 和当前 FastKS Q/P real modulus。60-bit case 的 `n7=65` 分支通过。
