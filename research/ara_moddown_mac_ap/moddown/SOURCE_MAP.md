# ModDown source and instruction map

## Frozen work and mathematics

One work is one output tower-coefficient update, not an entire tower or a
whole `moddown_step_rvv` call.  For tower `t`, coefficient `i`, with
`0 <= s=src[t][i] < q`, `0 <= w=switched[t][i] < q`:

```text
d    = (s - w) mod q = s-w                 if s >= w
                       s+q-w               if s < w
P    = d * pinv[t]
lo   = low64(P); hi = high64(P)
x1   = (lo >> n_shift) | (hi << (64-n_shift))
qest = ((x1*mu low) >> n7) | ((x1*mu high) << (64-n7))
r0   = lo - qest*q                // U64 RVV subtraction
r1   = r0 - q if r0 >= q
r2   = r1 - q if r1 >= q
out[t][i] = r2
```

The source separates (A) tower traversal/setup at lines 79--93, (B) this
coefficient arithmetic at lines 94--105, and (C) `barrett_vx` at lines 48--72.
The work definition includes B+C; it excludes scalar `msb`/shift setup and
array-base traversal.  All vector values are e64,m1; the frozen dump’s
`vsetvli` gives VL=8 on `2_lanes_512`.

## Source → final RVV lowering

| Source | Meaning | final dump site | actual RVV | FU |
|---|---|---|---|---|
| 96--97 | load `s,w` | 0x8a4, 0x8ac | `vle64.v` ×2 | VLSU |
| 98--101 | borrow, raw difference, select `diff_q` | 0x8b0..0x8b8 | `vmsltu.vv`; `vsub.vv`; masked `vadd.vx` | MASK, ALU, ALU |
| 51--52 | product limbs | 0x8bc, 0x8c0 | `vmulhu.vx`, `vmul.vx` | MFPU ×2 |
| 54--56 | reconstruct `x1` | 0x8c4..0x8cc | `vsrl`, `vsll`, `vor` | ALU ×3 |
| 58--59 | `x1*mu` limbs | 0x8d0, 0x8d4 | `vmulhu.vx`, `vmul.vx` | MFPU ×2 |
| 61--63 | reconstruct `qest` | 0x8d8..0x8e0 | `vsrl`, `vsll`, `vor` | ALU ×3 |
| 65--66 | `qest*q`, residual | 0x8e4..0x8e8 | `vmul.vx`, `vsub.vv` | MFPU, ALU |
| 68--71 | two residual corrections | 0x8ec..0x900 | `vmsltu.vx`, `vmnot.m`, masked `vsub.vx`, twice | MASK, MASK, ALU |
| 104 | store output | 0x90a | `vse64.v` | VLSU |

The intrinsic source says `vmerge`, but the frozen compiler lowered it to a
masked destructive add.  This document uses the emitted instruction graph,
not an assumed merge instruction.

## Static accounting

This is the selected e64,m1 loop body at dump 0x894--0x90a.  A vector site
executes once per VL=8 work units, i.e. its expected dynamic executions/work is
`1/8`; tower setup and loop branch are outside this table.

| Class | static sites | executions/work | notes |
|---|---:|---:|---|
| vector loads / stores | 2 / 1 | 0.250 / 0.125 | `s,w` / `out` |
| `vmulhu` / `vmul` | 2 / 3 | 0.250 / 0.375 | 5 MFPU sites |
| `vadd` / `vsub` | 1 / 4 | 0.125 / 0.500 | add is borrow-masked |
| shifts / OR | 4 / 2 | 0.500 / 0.250 | `x1`, `qest` |
| compare | 3 | 0.375 | all `vmsltu` after lowering |
| `vmnot.m` | 2 | 0.250 | inversion for conditional subtract |
| masked ALU | 3 | 0.375 | borrow add + two corrections |
| merge/select instruction | 0 | 0 | selection fused into masked add |
| branch | 2 loop sites | amortized | scalar control, not per-lane correction |
| `vsetvli` | 1 | 0.125 | other/control |

Operation mix per work, expressed as vector instruction sites divided by VL:
MFPU `5/8`, ALU `11/8` (add/sub/shift/OR), MASK `5/8` (three compares plus two
`vmnot`), VLSU `3/8`, other `1/8 vsetvli`.  This is instruction demand, not a
throughput model.
