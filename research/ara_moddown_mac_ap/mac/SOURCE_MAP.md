# Modular MAC source and instruction map

## Frozen work and benchmark layer

The audited core is `poly_mac_rvv`, invoked by the formal modular-MAC path. It
is neither `poly_mac_modmul_rvv` (product only) nor the two-output/multi-digit
FastKS traversal.  One work is one tower/coefficient update:

```text
p    = Barrett(a[i] * b[i]; q, mu, n_shift, n7)
sum  = old_acc[i] + p
new_acc[i] = sum - q if sum >= q, otherwise sum
```

The FastKS direct benchmark iterates digits/towers and calls this same core for
each of two accumulators; that outer traversal is intentionally not folded into
one MAC work.  Source location: `pmul/poly_mac_rvv.c:5-40,120-145`.

The `<64` quotient reconstruction selected in the shown dump is:

```text
x1   = (lo_ab >> n_shift) | (hi_ab << n64)
qest = (lo2 >> n7) | (hi2 << n764)
r0   = lo_ab - qest*q
r1   = r0 - q if r0 >= q
p    = r1 - q if r1 >= q
new_acc = old_acc + p - q if old_acc+p >= q
```

For 60-bit call sites, source has the alternate `n7>=64` reconstruction
`qest=hi2>>(n7-64)` (lines 21--30); it changes only the q-estimate shift/or
subgraph, not product or accumulator semantics.

## Source → final RVV lowering

| Source | meaning | dump site (`poly_mac_rvv`) | RVV | FU |
|---|---|---|---|---|
| 131--135 | broadcast q/mu; load `a,b,acc` | 0x8fa..0x90e, 0x944 | `vmv.v.x` ×2; `vle64.v` ×3 | other; VLSU |
| 11--12 | product limbs | 0x910, 0x914 | `vmulhu.vv`, `vmul.vv` | MFPU ×2 |
| 14--16 | `x1` | 0x918..0x920 | shifts ×2, `vor` | ALU |
| 18--19 | reciprocal product limbs | 0x924, 0x928 | `vmulhu.vv`, `vmul.vv` | MFPU ×2 |
| 23--25 | `qest` | 0x92c..0x934 | shifts ×2, `vor` | ALU |
| 32--38 | `qest*q`, residual and product C1/C2 | 0x938..0x950 | `vmul`, `vsub`, `vmsleu q,res`, masked `vsub` twice | MFPU, ALU, MASK |
| 140--143 | add to acc and correction | 0x954..0x962 | `vadd`, `vmsleu q,sum`, masked `vsub`, `vse64` | ALU, MASK, VLSU |

The core dump is e64,m1.  The actual code places the acc load at 0x944 between
production of C1’s predicate and its masked subtract; that is an independent
memory operation, not a change to the arithmetic node dependencies.

## Static accounting

For the selected `n7<64` body (0x8ea--0x966), every vector site executes once
per VL=8 works.  The alternate `n7>=64` shift path has dynamic count zero on a
`n7<64` invocation; it is separately emitted in the static ELF.

| Class | static selected sites | executions/work | notes |
|---|---:|---:|---|
| vector loads / stores | 3 / 1 | 0.375 / 0.125 | `a,b,old_acc` / new acc |
| `vmulhu` / `vmul` | 2 / 3 | 0.250 / 0.375 | 5 MFPU sites |
| `vadd` / `vsub` | 1 / 4 | 0.125 / 0.500 | residual 3 + acc 1 |
| shifts / OR | 4 / 2 | 0.500 / 0.250 | normal q-estimate path |
| compare | 3 | 0.375 | C1, C2, accumulator |
| masked ALU | 3 | 0.375 | C1, C2, P2 subtracts |
| merge/select / `vmnot` | 0 / 0 | 0 / 0 | direct compare polarity |
| `vmv.v.x` broadcast | 2 | 0.250 | q and mu; other |
| branch | 3 sites | amortized | VL loop and `n7` scalar path |
| `vsetvli` | 1 | 0.125 | other/control |

Operation mix per work: MFPU `5/8`; ALU `11/8`; MASK `3/8`; VLSU `4/8`;
other `3/8` (two broadcasts plus vsetvl).  It is a static instruction-demand
description, not a generic peak calculation.
