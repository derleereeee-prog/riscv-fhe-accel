# Observer Usage Guide

Choose by measurement question; specialized observers are intentionally not unified.

| Question | Recommended observer | Analysis | Measures | Does not prove |
|---|---|---|---|---|
| Instruction identity | current canonical identity observer used by the experiment | identity parser | UID/native instruction identity | causality or total performance |
| Scoreboard RAW dependency | Barrett V8-family canonical entry `analysis/barrett/raw_dependency/` | V8 dependency analysis | RAW/ready dependency events | FU saturation without matching taps |
| FU launch/cadence | Barrett V12 specialized entry `analysis/barrett/cadence/` | cadence parser | accept/WB cadence and gaps | single RTL blocking cause |
| VLSU/WB precedence | Barrett V6c specialized entry `analysis/barrett/vlsu_wb/` | V6c analysis | vector load/store and WB ordering | arithmetic correctness |
| Operand gating | V10 specialized entry `analysis/barrett/operand_gating/` | V10 analysis | operand gating events | general pipeline behavior |
| NTT dependency/operand delivery | NTT dependency closure v1 `analysis/ntt/dependency/` | reducer | RAW closure and delivery latency | unrelated NTT stage utilization |
| NTT stage/FU closure | NTT hardware closure v1 `analysis/ntt/hw_closure/` | collector | stage/FU closure | general causal scoreboard proof |
| Generic functional execution | `external_repos/ara/hardware/tb/ara_tb_verilator.sv` | experiment runner | functional completion and basic cycles | causal microarchitectural explanation |

Do not create a new observer before checking this guide and `OBSERVER_CAPABILITY_MAP.tsv` if present. For a new question: define the signal/event contract, check a canonical observer, reuse it when sufficient, and extend only when a concrete missing signal blocks the measurement. Record why reuse was insufficient. Never create an `ultimate_observer.sv` or `generic_all_observer.sv` without proof that specialized contracts are safely replaceable.
