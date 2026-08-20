# Observer capability and schema index

Observer RTL remains only in `external_repos/ara/hardware/tb/`. This directory contains metadata, not RTL and not a universal parser.

| Question | Observer | Event schema | Canonical analysis | Scope / limitation |
|---|---|---|---|---|
| Barrett RAW / scoreboard | V8-family Barrett observer | `ARA_V8_SCORE`, UID/edge fields | `analysis/barrett/raw_dependency/` | dependency edges; not complete stall causality |
| Barrett cadence | V12 cadence observer | `ARA_V12_REQ`, `ARA_V12_QUEUE` | `analysis/barrett/cadence/` | sampled release/cadence; not all readiness reasons |
| Barrett VLSU/WB | V6c observer | `ARA_V6C_VLSU`, `ARA_V6C_VSTU`, WB events | `analysis/barrett/vlsu_wb/` | specialized memory/WB ordering |
| Barrett gating | V10 observer | `ARA_V10` gating events | `analysis/barrett/operand_gating/` | operand gating only |
| Candidate S attribution | V13 traces with V8/V12 context | V13 trace fields | `analysis/barrett/candidate_s/` | attribution, not replacement observer |
| NTT dependency | `ara_ntt_dependency_closure_v1.sv` | `ARA_NTT_EDGE_*` | `analysis/ntt/dependency/` | operand delivery/RAW; limited FU boundary |
| NTT hardware closure | `ara_ntt_hw_closure_v1.sv` | `ARA_NTT_HW_*` | `analysis/ntt/hw_closure/` | stage/lane/FU closure |
| Generic functional run | `ara_tb_verilator.sv` | Core Test/hw-cycles/AXI | workflow runner | not a causal observer |

Schemas are specialized. Unknown schema must fail closed; do not silently make one parser accept V6/V8/V10/V12/NTT events heuristically. Check this index before creating an observer. Historical V5–V17 scripts remain in place and are not all canonical.
