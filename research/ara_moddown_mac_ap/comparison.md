# Structural comparison with frozen Barrett and NTT evidence

This table is structural only.  It does not transfer Barrett/NTT speedups or
numeric bounds to ModDown/MAC.

| Property | Barrett | NTT | ModDown | MAC |
|---|---|---|---|---|
| modular corrections/work | 2 residual | 3 butterfly paths | borrow + 2 residual | 2 product residual + 1 acc |
| MASK-mediated corrections | 2 in baseline | 3 in O0 | 3 | 3 |
| serial corrections | two Barrett tail sites | C1/C2/C3 depend on butterfly values | M2 before, then C1→C2 | P1 C1→C2, then P2 after add |
| branchless candidate | validated `vsub+vminu` | C1/C2/C3 validated | M2 `vadd+vminu`; C1/C2 `vsub+vminu`, SAFE | P1/P2 `vsub+vminu`, SAFE |
| independent work available | yes | stage/reuse dependent | yes for distinct updates | product path yes; accumulator join recurs |
| recurrence across work | synthetic stream state | butterfly/state scheduling | reference-stream state only; full updates independent | semantic `acc_n -> acc_(n+1)` |
| likely ILP opportunity | reached 2 streams | I4 only with enough twiddle reuse | permitted, observed +1.91% only | product/acc overlap is algebraically possible; multi-acc measured no gain |

Frozen evidence: Barrett Candidate S replaced compare/masked subtraction with
`vsub+vminu` and reduced its full kernel 17.79%; NTT branchless correction plus
schedule work is separately closed out in `research/ara_ntt_final_closeout`.
Those are precedents for an *audited candidate process*, not performance
predictions for this directory’s SAFE sets.
