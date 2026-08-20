# Ara NTT hardware-utilization and stall closure

## Result

`BEST_NTT = H4` remains frozen.  The canonical forward comparison is K0
`382,918` cycles versus H4 `359,329` cycles: `-23,589` (`-6.1603%`).

The observer ran the archived, forward-only frozen ELF variants.  Their
runtime harness windows are K0 `382,688` and H4 `358,854`; these must not be
substituted for the canonical whole-app forward numbers above.

All runs printed `FORWARD_ONLY_TRACE_SUCCESS`.  The 12 deterministic windows
are derived from the ELF's existing `ARA_NTT_STAGE` start/end timing arrays.
The reducer checks all 12 start/end pairs and requires every window length to
equal the application-reported stage length.  No stage is inferred from a
neighbouring instruction PC.

## Aggregate observer result

| Metric | K0 | H4 |
| --- | ---: | ---: |
| ALU issue-ownership utilization | 53.67% | 42.75% |
| MFPU issue-ownership utilization | 18.66% | 15.91% |
| VLSU issue-ownership utilization | 46.77% | 46.37% |
| MFPU source-not-ready lane-cycles | 69,110 | 40,448 |
| MFPU FU-ready wait lane-cycles | 0 | 0 |
| MFPU V4 raw scoreboard stalls | 32,246 | 10,752 |
| MFPU V4 VRF denials | 0 | 0 |
| VLSU AXI/address wait cycles | 28,681 | 27,338 |

`ALU/MFPU/VLSU utilization` here means the percentage of the forward runtime
window for which the bound FU's issued instruction context is occupied (ALU
and MFPU are lane-averaged).  It is not a claim that the physical execution
pipe accepted a new instruction every occupied cycle.

## Attribution

H4's benefit is concentrated in I4 stages 3–9.  Their stage times decline
from K0 `30,046–31,896` to H4 `25,617–30,373` cycles, while stages 10–11
remain serial and are respectively `34,479` and `38,904` cycles.  Across the
forward window, MFPU source-not-ready time falls by 28,662 lane-cycles
(`-41.5%`), and the V4 MFPU scoreboard-stall observation falls by 21,494
lane-cycles (`-66.7%`).  That is direct evidence that I4 hides MFPU RAW
latency.

There is no observed MFPU pipe-ready/FU-unavailable wait, and no observed V4
VRF denial in either version.  H4 raises no VLSU occupancy or address-wait
pressure: VLSU occupancy remains about 46% and AXI wait changes only from
28,681 to 27,338 cycles.

## Classification and closure

**BEST_NTT is dependency/latency-bound, not throughput- or VLSU-bound.**

No measured FU reaches the 90% saturation criterion; MFPU is only 15.91%
occupied and shows substantial source-not-ready/scoreboard reduction from
K0 to H4.  There are therefore still execution holes rather than a proven Ara
throughput roof.  The remaining mechanism is MFPU operand readiness / RAW
latency, with stage10–11 serial-tail work.

`frontend/issue full-idle gap`: **UNRESOLVED**.  `ALU-specific scoreboard
cause`: **UNRESOLVED**.  The available bind taps directly support MFPU source,
pipe-ready, VRF, PE-backpressure, and VLSU handshake claims; they do not
support a complete exclusive stall decomposition, so overlapping counters in
`stall_breakdown.csv` must not be summed.

**NTT kernel-local optimization: CLOSED FOR NOW, but identified remaining
mechanism = MFPU RAW/operand readiness.**  No kernel change was made by this
closure task.
