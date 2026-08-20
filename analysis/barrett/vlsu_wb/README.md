# Barrett VLSU / WB precedence

Original SHA-256: `040aef3b7e5c48ac28364468ae6ca8304678e8c6ee434acd73c4f6204b2bd14b`; promotion: `PROMOTE_COPY`; initial copy unchanged.

Canonical analyzer: `analyze_v6c.py`; observer: V6c specialized VLSU/VSTU and result/WB events. It measures request/completion, store precedence, result readiness, and writeback ordering. It is not a generic proof of every Ara memory dependency. Origin: `archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/historical_tooling/scripts/analyze_ara_barrett_v6c.py`.

Invoke with `--input-root <frozen-report-root> --output-root <runs/development/...>`; all generated CSVs are written to the development output root.
