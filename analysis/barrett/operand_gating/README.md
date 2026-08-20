# Barrett operand gating

Original SHA-256: `7621f5859f8e578a2f43cd5c70dd02717ea2f906f9bd1759b01a6ea9e0a92d9d`; promotion: `PROMOTE_COPY`; initial copy unchanged.

Canonical specialized analyzer: `analyze_v10_gating.py`; observer: V10 operand-valid/request-gating events. This remains separate from RAW and cadence analysis and does not prove complete readiness causality. Origin: `archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/historical_tooling/scripts/analyze_ara_barrett_gating_v10.py`.

The input remains an explicit frozen V9 CSV by default; output and summary now default to `runs/development/roofline/barrett_v10/`.
