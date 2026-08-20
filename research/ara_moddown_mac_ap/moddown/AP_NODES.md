# ModDown A–V node map

The table names vector values, so a paired high/low multiply is two nodes.  A
direct consumer is an instruction that reads that node’s value/mask; transitive
uses are deliberately omitted.

| Node | Source expression / final RVV | Inputs | Output | FU | Direct consumers |
|---|---|---|---|---|---|
| A | `vle64 src` | `src[t][i]` | `s` | VLSU | C, D |
| B | `vle64 switched` | `switched[t][i]` | `w` | VLSU | C, D |
| C | `vmsltu.vv s,w` | A/B | `borrow=(s<w)` | MASK | E (mask operand) |
| D | `vsub.vv s,w` | A/B | `d0=(s-w) mod 2^64` | ALU | E (data operand) |
| E | masked `vadd.vx d0,q,borrow` | C/D, q | `d=(s-w) mod q` | ALU | F, G |
| F | `vmulhu.vx d,pinv` | E, pinv | `hi_ab` | MFPU | I |
| G | `vmul.vx d,pinv` | E, pinv | `lo_ab` | MFPU | H, Q |
| H | `vsrl.vx lo_ab,n_shift` | G | `x1_lo` | ALU | J |
| I | `vsll.vx hi_ab,64-n_shift` | F | `x1_hi` | ALU | J |
| J | `vor.vv x1_lo,x1_hi` | H/I | `x1` | ALU | K, L |
| K | `vmulhu.vx x1,mu` | J, mu | `hi2` | MFPU | N |
| L | `vmul.vx x1,mu` | J, mu | `lo2` | MFPU | M |
| M | `vsrl.vx lo2,n7` | L | `qe_lo` | ALU | O |
| N | `vsll.vx hi2,64-n7` | K | `qe_hi` | ALU | O |
| O | `vor.vv qe_lo,qe_hi` | M/N | `q_est` | ALU | P |
| P | `vmul.vx q_est,q` | O, q | `q_rnd` | MFPU | Q |
| Q | `vsub.vv lo_ab,q_rnd` | G/P | `r0` | ALU | R, S |
| R | `vmsltu.vx r0,q`; `vmnot.m` | Q, q | `m1=(r0>=q)` | MASK | S (mask operand) |
| S | masked `vsub.vx r0,q,m1` | Q/R, q | `r1` | ALU | T, U |
| T | `vmsltu.vx r1,q`; `vmnot.m` | S, q | `m2=(r1>=q)` | MASK | U (mask operand) |
| U | masked `vsub.vx r1,q,m2` | S/T, q | `r2` | ALU | V |
| V | `vse64.v r2` | U, output address | `out[t][i]` | VLSU | none |

`R` and `T` each name the logical predicate node even though the emitted
sequence also contains `vmnot.m` to adapt the compiler’s mask polarity.
