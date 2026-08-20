# Current gem5 entry

`run_gem5.sh` is the canonical non-destructive gem5 wrapper for future runs.
`--check` validates the gem5 binary, model files, workload, and source hashes
without creating output. `--run` requires a new `--run-id`, refuses to
overwrite an existing directory, prints model/config/workload identity, and
writes only below `runs/development/gem5/<run-id>/` unless an explicit output
root is supplied.

Example check:

```bash
tools/gem5/run_gem5.sh --check --workload standalone/kernels/automorph/bin/bench_automorph
```

Historical Makefile targets that invoke gem5 without `-d` remain legacy
writers to local `m5out/` and are recorded as a follow-up blocker; they are not
rewritten or replayed by Goal 3C.
