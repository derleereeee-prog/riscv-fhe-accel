# Modular MAC direct-RAW DAG and recurrence

```text
B(a) ─┬─> D(hi) ─> G ─┐
C(b) ─┘               ├─> H(x1) ─┬─> I(hi2) ─> L ─┐
      └─> E(lo) ─> F ─┘          └─> J(lo2) ─> K ─┼─> M(qest) -> N -> O(r0)
                     │                              │                    │
                     └──────────────────────────────┴────────────────────┘
O -> P(mask) ─┐                         O ─────────────────────────> Q(r1)
              └─────────────────────────────────────────────────────┘
Q -> R(mask) ─┐                         Q ─────────────────────────> S(p)
              └─────────────────────────────────────────────────────┘
A(acc_n) ─────────────────────────────────────────────┐
S(p) ──────────────────────────────────────────────────┼-> T(sum) -> U(mask) -> V(acc_n+1) -> W(store)
                                                         └────────────────────────────────────────────────
```

The edge labels are implicit in the node table: pairs into D/E are multiply
operands; E/N are residual-subtract operands; P/Q and R/S, U/V are each
predicate/data pair; A/S are accumulator-add operands.  Transitive arrows are
not drawn.

## Cross-work accumulator recurrence

```text
MAC_n:       B_n,C_n -> D..S = p_n      A_n = acc_n
                                          \      /
                                           T -> U -> V = acc_(n+1)
                                                          |
MAC_(n+1):                             A_(n+1) <---------+
```

`B_(n+1), C_(n+1), D_(n+1)..S_(n+1)` are independent of `acc_(n+1)`;
`T_(n+1)` is the first node that must wait for V.  This is an algebraic DAG
fact.  In the formal full source each call stores then reloads `acc`, while the
held FastKS variant keeps it in a register across digits.  Neither changes the
semantic V→next-A recurrence.

The frozen register-only data shows 18.1602 cycles/MAC at one accumulator,
18.2207 at two, and 18.2246 at eight.  Thus recurrence exists but is not shown
to be the throughput limiter of the fixed schedule; MFPU/reduction demand may
already dominate.  No causal FU attribution is inferred.
