# Barrett RAW / scoreboard dependency

Original SHA-256: `d9b89fd95455b88b6be06fcb8eb5bd37074cd925092a387b4258d834b67b8f88`; promotion: `PROMOTE_COPY`; initial copy unchanged.

Question: which producer/consumer UID edges and dependency gaps dominate Barrett timing?

- Canonical analyzer: `analyze_v8_uid_critical_path.py` (promoted copy; original remains historical).
- Required observer: V8-family Barrett observer and V8 UID/edge event schema.
- Run from the historical trace layout or provide the analyzer's expected files; unknown layouts fail rather than being guessed.
- Outputs: V8 UID/edge tables and critical-path summaries.
- Does not prove complete RTL stall causality, FU saturation, or global release ownership.
- Historical origin: `archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/historical_tooling/scripts/analyze_barrett_v8_uid_critical_path.py`.

Invoke with `--input-root <frozen-report-root> --output-root <runs/development/...>`; the frozen report tree is input-only.

Future edits belong here; the historical script and reports remain unchanged.
