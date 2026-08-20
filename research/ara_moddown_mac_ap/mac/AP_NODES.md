# Modular MAC A–W node map

| Node | Source expression / RVV | Inputs | Output | FU | Direct consumers |
|---|---|---|---|---|---|
| A | `vle64 old_acc` | old accumulator | `acc_n` | VLSU | T |
| B | `vle64 a` | multiplicand a | `a` | VLSU | D, E |
| C | `vle64 b` | multiplicand b | `b` | VLSU | D, E |
| D | `vmulhu.vv a,b` | B/C | `hi_ab` | MFPU | G |
| E | `vmul.vv a,b` | B/C | `lo_ab` | MFPU | F, O |
| F | `vsrl.vx lo_ab,n_shift` | E | `x1_lo` | ALU | H |
| G | `vsll.vx hi_ab,n64` | D | `x1_hi` | ALU | H |
| H | `vor.vv x1_lo,x1_hi` | F/G | `x1` | ALU | I, J |
| I | `vmulhu.vv x1,mu` | H, mu | `hi2` | MFPU | L |
| J | `vmul.vv x1,mu` | H, mu | `lo2` | MFPU | K |
| K | `vsrl lo2,n7` | J | `qe_lo` | ALU | M |
| L | `vsll hi2,n764` | I | `qe_hi` | ALU | M |
| M | `vor qe_lo,qe_hi` | K/L | `q_est` | ALU | N |
| N | `vmul.vv q_est,q` | M, q | `q_rnd` | MFPU | O |
| O | `vsub.vv lo_ab,q_rnd` | E/N | `r0` | ALU | P, Q |
| P | `vmsleu.vv q,r0` (semantic `r0>=q`) | O, q | `p1m1` | MASK | Q |
| Q | masked `vsub r0,q,p1m1` | O/P, q | `r1` | ALU | R, S |
| R | `vmsleu.vv q,r1` (semantic `r1>=q`) | Q, q | `p1m2` | MASK | S |
| S | masked `vsub r1,q,p1m2` | Q/R, q | `p=(a*b mod q)` | ALU | T |
| T | `vadd.vv acc_n,p` | A/S | `sum` | ALU | U, V |
| U | `vmsleu.vv q,sum` (semantic `sum>=q`) | T, q | `p2m` | MASK | V |
| V | masked `vsub sum,q,p2m` | T/U, q | `acc_(n+1)` | ALU | W; next work A |
| W | `vse64 acc_(n+1)` | V, acc address | memory result | VLSU | none |

In a 60-bit `n7>=64` call, replace K/L/M with one `vsrl hi2,(n7-64)` node;
all direct edges before I and after M remain unchanged.  The source’s `vmv` q/
mu broadcasts are loop-local constant setup and have no produced arithmetic
value in this table.
