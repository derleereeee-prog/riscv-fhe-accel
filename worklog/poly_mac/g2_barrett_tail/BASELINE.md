# G2 Barrett Tail 固定 baseline

最后更新：2026-07-23

## FastKS

来源：父专题真实 FastKS 受控矩阵。

| 项目 | 固定值 |
|---|---:|
| Ara config | `2_lanes_512` |
| N | 256 |
| digits | 3 |
| output towers | 10 |
| accumulator | 两路 |
| held-full HW | 314,627 |
| correctness | SUCCESS |
| cycles/product | 约 20.48 |

## ModDown

来源：`hardware_baseline/logs/ntt_fix_moddown_20260713_194527/run_moddown_n256_q7.log`。

| 项目 | 固定值 |
|---|---:|
| N | 256 |
| sizeQ | 7 |
| HW cycles | 47,705 |
| coefficient count | 1,792 |
| cycles/coefficient | 约 26.62 |
| correctness | SUCCESS |

## G2 对照口径

G2 不改变前半段 `vmulhu/vmul → shift/or → qest`，只替换：

```text
qest*q → remainder → conditional correction
```

因此必须分别报告：

- product/reduction tail cycles；
- 总 kernel cycles；
- correctness；
- FastKS 与 ModDown 的复用性；
- 新增状态和硬件成本。
