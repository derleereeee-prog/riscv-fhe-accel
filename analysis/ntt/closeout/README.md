# NTT closeout workflow

Frozen closeout scripts are archived under `archives/phase/2026-08-15/ntt_closeout/experiment/scripts/` because they remain tightly coupled to the frozen evidence layout. They are not current tooling. Current N=4096 development uses `external_repos/ara/apps/fhe_ntt_openfhe_n4096/run_active.sh --check|--build|--run` and writes to `runs/development/ntt_n4096/<run-id>/`.
