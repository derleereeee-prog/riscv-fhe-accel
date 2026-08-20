# NTT dependency closure

Original SHA-256: `76f8fa1b590933531ef32ca6af85b0660096454c5b624ba9365657d535f9d9c1`; promotion: `PROMOTE_COPY`; initial copy unchanged.

Canonical reducer: `reduce_dependency_closure.py`; observer: `external_repos/ara/hardware/tb/ara_ntt_dependency_closure_v1.sv`; source origin: `research/ara_ntt_dependency_closure/scripts/`. It analyzes operand delivery and RAW closure for the NTT dependency experiment. Stable producer opcode identity and exact FU-accept boundaries remain limited; this is not a generic Barrett/NTT reducer.
