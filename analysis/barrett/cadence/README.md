# Barrett FU cadence

Original SHA-256: `8b3a894c945409384c66ac019d3a311598f9bc84e188d3102c68629bca1180a5`; promotion: `PROMOTE_COPY`; initial copy unchanged.

Question: what FU accept, request/queue, sampled release, and writeback cadence is visible in the frozen trace?

Canonical analyzer: `analyze_v12_cadence.py`; observer: V12 cadence events. It distinguishes FU accepts, queue/request timing, and sampled release state. It is not a complete causal RTL stall decomposition and does not provide every ready/blocked reason. Origin: `archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/historical_tooling/scripts/analyze_ara_barrett_cadence_v12.py`.

Invoke with `--input-root <frozen-report-root> --output-root <runs/development/...>`; outputs never default to the frozen evidence tree.
