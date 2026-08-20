# Ara ModDown / modular MAC A–P audit

Frozen scope: `2_lanes_512`, RVV e64,m1, effective `VL=8`.  This is a
source/disassembly/dataflow audit only: no kernel, schedule, layout, mask, or
ELF was changed.

## Decision screen

```text
MODDOWN
work definition       = one (tower t, coefficient i) update:
                        out = Barrett((src[t][i] - switched[t][i]) mod q[t]
                                      * pinv[t]; q[t], mu[t])
A–P critical chain    = load/borrow -> corrected diff -> product limbs -> x1
                        -> quotient limbs -> q_est -> remainder -> C1 -> C2
MASK sites             = M2 borrow correction; M1 Barrett C1 and C2
branchless-safe sites  = M2, M1-C1, M1-C2 (all SAFE)
highest-priority       = C1/C2 compare+vmnot+masked-sub tail (R->S->T->U)

MAC
work definition       = acc_new = (old_acc + (a*b mod q)) mod q
A–P critical chain    = product limbs -> x1 -> quotient limbs -> q_est
                        -> remainder -> P1-C1 -> P1-C2 -> add -> P2 -> acc_new
accumulator recurrence = V_n (acc_new) -> old_acc input of MAC_(n+1)
MASK sites             = P1 product C1/C2; P2 accumulator correction
branchless-safe sites  = P1-C1, P1-C2, P2 (all SAFE)
highest-priority       = P1 two-correction Barrett tail; P2 is second
```

`SAFE` means only that the stated compare-plus-masked operation has a strict
unsigned-RVV `vsub` + `vminu` / `vadd` + `vminu` equivalent under the frozen
operand invariants.  It is **not** authorization to change the kernel, and it
does not predict a speedup.

## Evidence and boundary

* ModDown source: `external_repos/ara/apps/fhe_moddown_step/kernel/moddown_step.c`.
  The frozen full-point disassembly is `report/roofline_ara_fhe/logs/roofline_v2_baseline/moddown_step_u64/app.dump`.
* MAC source: `pmul/poly_mac_rvv.c`; the direct FastKS benchmark calls it at
  `external_repos/ara/apps/fhe_fastks_direct/main.c:213-224`.  The frozen
  modular-MAC disassembly is `report/roofline_ara_fhe/logs/roofline_v2_baseline/modular_mac_u64/app.dump`.
* The V2b register-only references measure 20.0215 cycles/update for natural
  ModDown and 19.6455 best at 8 streams (only 1.91% better); MAC is 18.1602
  cycles/MAC at one accumulator and becomes 18.2246 at eight.  They establish
  a scheduling observation, not a FU-cause attribution.

The source→instruction→node→edge closure is in the two subdirectories.
`comparison.md` gives the bounded Barrett/NTT structural comparison.

## Ranked opportunities (analysis, not candidates)

### ModDown

1. **R→S→T→U:** replace each Barrett correction’s predicate path only after a
   separate candidate is authorized.  The dump contains `vmsltu`, `vmnot.m`,
   masked `vsub`; branchless selection is safe.
2. **E→F/G→J→K/L→O→P→Q:** the long product/quotient/remainder RAW chain is
   the next structural target; it crosses MFPU and ALU/VRF materialisation.
3. **Cross-update ILP:** E..U for independent `(t,i)` updates is algebraically
   independent, but the measured gain is only 1.91%; do not prioritize streams.
4. **A/B/V:** two loads and one store per update remain after arithmetic work;
   constant `q/pinv/mu` is scalar tower metadata, already reused within a tower.
5. **Fusion:** only a future operation-fusion study may hide the Barrett chain;
   this audit makes no fusion claim.

### MAC

1. **P→Q→R→S:** product Barrett C1/C2 are SAFE correction candidates and lie
   before the accumulator join.
2. **U→V:** the accumulator correction is SAFE, but one correction rather than
   two and follows the product chain.
3. **B/C/D..S versus recurrence:** `a_(n+1), b_(n+1)` and its product/reduction
   do not mathematically need `acc_n`; only T/V do.  The present source does
   not schedule that overlap as a separate product pipeline.
4. **Cross-accumulator ILP:** DAG permits it, but the register-only 1/2/4/8
   results show no gain (indeed a small regression); it is not a current priority.
5. **Fusion:** a future fused reduction-tail/add study must preserve the
   separate P1 and P2 numerical proofs.

## Safe-candidate set

```text
ModDown_SAFE_CANDIDATES = { M2_borrow_add_min, M1_C1_sub_min, M1_C2_sub_min }
MAC_SAFE_CANDIDATES     = { P1_C1_sub_min, P1_C2_sub_min, P2_acc_sub_min }
```

No source was changed and no staircase/performance candidate was run.
