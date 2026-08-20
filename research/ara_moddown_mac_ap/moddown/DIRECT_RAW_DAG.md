# ModDown direct-RAW DAG

```text
A(s) ─┬─> C(borrow) ─┐
B(w) ─┘              ├─> E(d) ─┬─> F(hi) ─> I ─┐
A,B ─────> D(d0) ────┘         └─> G(lo) ─> H ─┼─> J(x1)
                                      │          │
                                      └────> Q <─┘
J ─> K(hi2) ─> N ─┐
J ─> L(lo2) ─> M ─┼─> O(qest) ─> P(q*qest) ─> Q(r0)
Q ─> R(m1) ─┐                         Q ───────────> S(r1)
             └───────────────────────────────────────┘
S ─> T(m2) ─┐                         S ───────────> U(r2) ─> V(store)
             └────────────────────────────────────────────────┘
```

Every arrow has a single operand-level meaning:

* A/B→C are compare operands; A/B→D are subtraction operands; C/D→E are the
  mask and old destination of masked add.
* E→F/G supplies both product operands.  F→I and G→H reconstruct `x1`; G→Q
  is the low product limb used by the residual subtraction.
* J→K/L, K→N, L→M, M/N→O, O→P, and P/G→Q are the quotient/remainder chain.
* Q→R/S, R→S; S→T/U, T→U are each correction’s data/mask pair; U→V is store
  data.  No A→Q or E→Q edge is shown because those are transitive.

The longest arithmetic dependency reaches the first correction through
`E→(F/G)→(H/I)→J→(K/L)→(M/N)→O→P→Q→R→S`, then T→U.  Independent updates have
separate A..V values: the DAG permits interleaving, but the frozen register
experiment improves only from 20.0215 to 19.6455 cycles/update.
