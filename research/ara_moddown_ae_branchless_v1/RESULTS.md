# Ara ModDown — A–E Borrow Correction Branchless V1

## Conclusion

```text
B0 full cycles = 47,699
A1 full cycles = 46,355

delta     = -1,344 cycles
reduction = 2.817669%
speedup   = 1.028994x

correctness        = PASS (three A1 full RTL replays; all coefficients)
branchless borrow  = SAFE
DECISION           = KEEP_A1
MODDOWN_AE_BEST    = A1
```

`A1` changes only the ModDown A–E borrow correction.  Its full-kernel result
is repeatable, faster than frozen B0, and does not alter the Barrett F–U
algorithm, vector memory traffic, SEW, LMUL, VL, input, constants, traversal,
or Ara RTL.  The next eligible experiment is the separately scoped Barrett-tail
V2 staircase; it is not included here.

## Frozen baseline

| Item | B0 / A1 value |
|---|---|
| Work | one `(tower t, coefficient i)` update; `out=Barrett(((src-w) mod q)*pinv; q,mu)` |
| Full parameters | `N=256`, `sizeQ=7`, hence 1,792 updates/pass |
| Ara / RVV | `2_lanes_512`, e64,m1, effective VL=8 |
| Compiler | clang 18.1.3-style LLVM command recorded in `a1/build.log`; same flags as B0 (`-O3`, target `riscv64-linux-gnu`) |
| Simulator/method | frozen detached baseline monitor, ELF loaded with `-l ram,<elf>,elf`; warm full ModDown measurement window |
| B0 artifact | copied frozen `moddown_step_warm_u64` ELF/disassembly and three replay logs under `baseline/` |
| A1 artifact | independently built ELF/disassembly and three replay logs under `a1/` |

The source snapshot diff is limited to `source/moddown_step_b0.c` versus
`source/moddown_step_a1.c`.  No existing baseline file was overwritten.

## A–E mathematics

With `R=2^64`, canonical `0 <= s,w < q`, B0 computes:

```text
d0     = (s-w) mod R
borrow = (s<w)
d      = borrow ? (d0+q mod R) : d0
```

A1 instead computes:

```text
d0  = (s-w) mod R
tmp = (d0+q) mod R
d   = min_u(d0,tmp)
```

The formal ModDown modulus is tower-local
`q[t] = 1125899906842597 - 4096*t`, `t=0..6`.  Thus
`q_max=1125899906842597 < 2^50`, and
`2*q_max=2251799813685194 < 2^51 < R`.

## Branchless proof

For `s>=w`, `d0=s-w` is in `[0,q)`.  Because `2q<R`, `tmp=d0+q` does
not overflow and is strictly greater than `d0`; `min_u(d0,tmp)=d0`.

For `s<w`, write `delta=w-s`, with `0<delta<q`.  Then `d0=R-delta`, while
`tmp=(R-delta+q) mod R=q-delta` is in `(0,q)`, hence `tmp<d0`; the minimum is
`q-(w-s)`.  This is exactly `(s-w) mod q`.

Therefore **A1 SAFE** for the frozen parameters.  This proof covers only A–E;
it neither changes nor proves a new Barrett-tail optimization.

## Correctness

| Gate | B0 | A1 |
|---|---|---|
| Scalar reference comparison over all 7×256 outputs | PASS in frozen run logs | PASS in all three replays |
| App `SUCCESS.` | PASS | PASS |
| Ara `Core Test *** SUCCESS ***` | PASS | PASS |
| Edge formula test | B0 expression is reference | PASS: 8 explicit edges + 1,000,000 deterministic random canonical pairs |

The host edge test source is `edge_test/borrow_a1_host.c`; it explicitly covers
`s=w`, `(0,0)`, `(q-1,0)`, `(0,q-1)`, `s=w+1`, `w=s+1`, plus random canonical
inputs.  Its recorded result is `A1_BORROW_EDGE_TEST_PASS edges=8 random=1000000`.

## Static instruction closure

The full-loop prelude in B0 is:

```asm
vmsltu.vv v0, v8, v9
vsub.vv   v8, v8, v9
vadd.vx   v8, v8, q, v0.t
```

A1 is exactly:

```asm
vsub.vv   v8, v8, v9
vadd.vx   v9, v8, q
vminu.vv  v8, v8, v9
```

The A1 dump contains no borrow `vmsltu.vv` and no borrow masked `vadd`; it
contains `vminu.vv` at `0x800008e4`.  The F–U sequence remains the same:
five vector multiply sites, four shifts, two ORs, residual subtraction, then
the original two `vmsltu.vx -> vmnot.m -> masked vsub.vx` Barrett corrections.
Scalar register allocation swaps the registers holding `pinv` and `mu`; that
does not change the F–U opcode/dataflow sequence or constants.

## Dynamic instruction closure

There are `1792/8 = 224` e64,m1 vector iterations per full pass.

| Quantity | B0 | A1 | delta |
|---|---:|---:|---:|
| Scalar update semantics | 1,792 borrow compares + 1,792 masked adds | 1,792 ordinary adds + 1,792 unsigned mins | predicate path removed |
| Vector borrow compare sites executed | 224 | 0 | -224 MASK instructions |
| Vector borrow-add sites executed | 224 masked | 224 ordinary | predicate consumer removed |
| Vector `vminu` sites executed | 0 | 224 | +224 ALU instructions |
| Total vector instructions from A–E | 672 | 672 | 0 |
| VLSU algorithmic bytes | 28,672 read / 14,336 write | 28,672 read / 14,336 write | 0 |

Thus the static/dynamic closure is not “one vector instruction removed”: one
MASK compare is exchanged for one ALU `vminu` per vector iteration, while the
masked add becomes ordinary.  The full replay’s monitored AXI record confirms
identical VLSU algorithmic traffic (`ar=448`, `aw=224`, 3,584/1,792 beats).

## Full ModDown performance

All values are Ara `[hw-cycles]`; each column has three successful replays.

| Version | min | median | max | spread | cycles/update |
|---|---:|---:|---:|---:|---:|
| B0 | 47,699 | 47,699 | 47,699 | 0.000% | 26.617746 |
| A1 | 46,355 | 46,355 | 46,355 | 0.000% | 25.867746 |

`A1-B0=-1344` cycles; reduction is `(47699-46355)/47699=2.817669%`, and
speedup is `47699/46355=1.028994x`.

## Register-only control

Not run.  The existing V2b register-only source is explicit assembly and still
implements B0; altering it would create a separate hand-written benchmark.
This task’s decision is therefore based on the required full ModDown result,
not on a register-only surrogate and not on a new stream sweep.

## MASK / ALU movement

The instruction closure predicts, per full pass, `-224` MASK compare accepts
and `+224` ALU `vminu` accepts; MFPU and VLSU algorithmic work are unchanged.
The reused full-point monitor exposes only aggregate AXI traffic, not
MASK/ALU/MFPU accepts, dones, operand wait, FU busy, scoreboard wait, or
writeback timing.  Those microarchitectural mechanisms are **UNRESOLVED**;
they are not inferred from the cycle delta.

## Spill / register-pressure audit

| Check | B0 | A1 | result |
|---|---:|---:|---|
| ModDown frame | 112 B (`addi sp,-0x70`) | 112 B | unchanged |
| stack save/restore sites in function | 26 | 26 | unchanged |
| vector loads/stores in work body | 2 / 1 | 2 / 1 | unchanged |
| full ELF size | 70,280 B | 70,280 B | unchanged |
| A–E vector instruction count | 3 | 3 | unchanged; class movement only |
| code layout | same A–E/F–U loop structure | no added spill/load/store | no adverse layout evidence |

## Unresolved mechanisms

The measured 1,344-cycle reduction proves this exact A–E replacement is
beneficial in the frozen full kernel.  It does not identify how much is due to
predicate latency, mask dispatch, VRF traffic, ALU cadence, scoreboarding, or
another hidden resource because the available monitor does not expose them.

## Decision

**KEEP_A1.**  Correctness and all static gates pass; A1 is reproducibly faster
with unchanged full-work traffic and no spill/frame regression.  Freeze
`MODDOWN_AE_BEST=A1`; do not merge any R/S/T/U Barrett-tail change into this
result.  A separate V2 may evaluate the requested tail staircase.
