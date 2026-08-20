# ModDown MASK inventory and branchless proof

| Site | Node | compare condition | emitted consumer | meaning | class | result |
|---|---|---|---|---|---|---|
| borrow | C/E | `s < w` | masked `vadd d0,q` | make `s-w mod q` | M2 | SAFE |
| C1 | R/S | source `r0 >= q`; dump `!(r0<q)` | masked `vsub r0,q` | first Barrett residual subtract | M1 | SAFE |
| C2 | T/U | source `r1 >= q`; dump `!(r1<q)` | masked `vsub r1,q` | second Barrett residual subtract | M1 | SAFE |

There is no M3/M4/M5 site in the forward arithmetic core.  Tail handling is
the `vsetvli`-selected VL, not a per-lane predicate consumer.  The two `vmnot`
instructions are mask-polarity conversion, not independent mathematical masks.

## Strict equivalences

### M2 borrow correction: add + minimum

Let `d0 = (s-w) mod 2^64` and `tmp=(d0+q) mod 2^64`.  For no borrow,
`d0=s-w` and `tmp=d0+q>d0`, so `min_u(d0,tmp)=d0`.  For borrow,
`d0=2^64+s-w` and `tmp=q+s-w` after the intentional U64 wrap, which is in
`[0,q)` and is smaller than `d0`.  Thus

```text
(s < w) ? (d0+q) : d0  ==  vminu(d0, d0+q).
```

The needed range is `0 < q < 2^63`, so that no-borrow `d0+q` cannot wrap and
become spuriously small.  The frozen synthetic ModDown values start at
`1125899906842597 < 2^50`, decrease by 4096 per tower, and source inputs are
reduced modulo their `q`; consequently `2q < 2^51 < 2^64`.  **SAFE.**

### M1 Barrett correction: subtract + minimum

For any unsigned 64-bit `x` and `0<q<2^64`, let `tmp=(x-q) mod 2^64`.
If `x>=q`, `tmp=x-q<x`; if `x<q`, `tmp=2^64+x-q>x`.  Therefore, without an
upper residual bound:

```text
x - (x >= q ? q : 0) == vminu(x, x-q).
```

This is safe for both C1 and C2 as a replacement of their selection.  The
existing two-pass Barrett algorithm—not this identity—establishes that final
`r2` is canonical; the scalar/RVV check in the frozen benchmark validates the
same algorithm.  No normal path can be mis-selected by U64 wrap.  **SAFE.**

The two-correction source makes the pre-C1 residual range relevant to Barrett
correctness, but not to the `sub+min` equivalence.  It must not be silently
reused as a proof for a different reciprocal or modulus family.
