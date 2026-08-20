# NTT hardware closure

Original SHA-256: `017c900b76d9eeb85c86014c424e8647be8631789263317002f2a23d713d22ae`; promotion: `PROMOTE_COPY`; initial copy unchanged.

Canonical collector: `collect_hw_closure.py`; observer: `external_repos/ara/hardware/tb/ara_ntt_hw_closure_v1.sv`; source origin: `research/ara_ntt_hw_closure/scripts/`. It collects stage, lane, and FU/resource observations. It is distinct from scoreboard/operand dependency closure and must not be used as a replacement for it.
