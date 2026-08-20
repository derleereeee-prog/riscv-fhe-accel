# Modular MAC MASK inventory and branchless proof

| Site | Node | condition | consumer | meaning | class | result |
|---|---|---|---|---|---|---|
| product C1 | P/Q | `r0 >= q` | masked `vsub r0,q` | Barrett first residual correction | P1 | SAFE |
| product C2 | R/S | `r1 >= q` | masked `vsub r1,q` | Barrett second residual correction | P1 | SAFE |
| accumulator | U/V | `sum >= q` | masked `vsub sum,q` | canonical modular add | P2 | SAFE |

There is no P3 underflow/overflow correction and no P4 true lane-control mask
in the `poly_mac_rvv` forward core.  All three predicate consumers implement
modular correction.

## P1: product residual corrections

For each `x` in U64 and `0<q<2^64`, `vminu(x, x-q)` is exactly
`x-q if x>=q else x`, because the underflow value is `2^64+x-q > x`.
Therefore both P1 sites can individually be expressed as:

```text
tmp = vsub(x, q)
x   = vminu(x, tmp)
```

The equivalence is independent of the residual’s pre-correction upper bound.
The two-pass Barrett algorithm’s existing correctness contract is still what
makes S canonical.  **P1-C1 SAFE; P1-C2 SAFE.**

## P2: accumulator correction

The header precondition and source comment require `old_acc,a,b in [0,q)` and
the product path returns `p in [0,q)`.  Hence

```text
0 <= sum = old_acc + p <= 2q-2.
```

The frozen direct FastKS table includes q values up to
`1152921504606830593 < 2^60`; its 60-bit validation also passed boundary and
random tests.  Thus `sum < 2^61 < 2^64`: normal modular addition cannot wrap,
one correction suffices, and

```text
sum - (sum >= q ? q : 0) == vminu(sum, sum-q).
```

**P2 SAFE.**  The result would be UNSAFE if a caller supplied a non-canonical
accumulator or product, because then the one-subtract MAC contract itself—not
just this lowering—would no longer implement modular addition.
