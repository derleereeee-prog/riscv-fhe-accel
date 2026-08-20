# Current Roofline workflow

This is the canonical entry for future Roofline analysis. The former Roofline
tree is archived evidence and historical tooling; it is
not a current output directory.

## Current commands

Use the preserved V2 CSV/log bundle as an explicit read-only input and choose a
development output directory:

```bash
python3 analysis/roofline/validate_v2.py \
  --data-root archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/families/F01 \
  --output-root runs/development/roofline/<run-id>

python3 analysis/roofline/plot_v2.py \
  --data-root archives/phase/2026-07-27_to_08-10/roofline_barrett/experiment/families/F01 \
  --output-root runs/development/roofline/<run-id>
```

`plot_v2.py` emits a portable V2 point table; a future figure renderer can be
added without changing the frozen input contract. `analysis/roofline/run_v2.sh`
runs both commands and defaults only its output to
`runs/development/roofline/<run-id>`. It never writes to the historical tree.
No benchmark replay is implied by validation or plotting.

The current Roofline workflow is analysis/validation/plotting around explicit
inputs. New benchmark runners must be added here only after their input,
configuration, and output contract is documented.

## Barrett split

Barrett identity roles are already canonical elsewhere:

- V8 RAW / scoreboard: `analysis/barrett/raw_dependency/`
- V12 cadence: `analysis/barrett/cadence/`
- V6c VLSU/WB: `analysis/barrett/vlsu_wb/`
- V10 operand gating: `analysis/barrett/operand_gating/`
- Candidate S: `analysis/barrett/candidate_s/`

The V5–V17 scripts under the historical Roofline bundle remain historical
tooling and are not selected for new Barrett work.
