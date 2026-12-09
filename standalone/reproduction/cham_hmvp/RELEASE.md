# CHAM/RVV paper reproduction

This release contains the frozen experiment source, the paper's December results, and the server evidence snapshot from 5 December 2026. Start with the [release downloads](https://github.com/derleereeee-prog/riscv-fhe-accel/releases/tag/cham-reproduction-2026-12-09) and the [release manifest](../../../worklog/CHAM_GITHUB_RELEASE_20261209.json).

| Download | Contents |
| --- | --- |
| `cham-reproduction-inputs.zip` | Main HMVP fixture, MNIST model and fixtures, the recorded RISC-V guests, additional parameter-scan fixtures, and the ablation and sample-reuse inputs |
| `cham-server-evidence.zip` | Server run and plan snapshot, including failed runs and repair diagnostics, plus the local results used for the main comparison and December evaluation |
| `gem5-cham-o3.opt` | Frozen repaired gem5 executable used for the main and MNIST cases |
| `gem5-cham-o3-slide-order.opt` | Frozen slide-order repair executable used for the matched N=256 cases |

The evidence ZIP retains the server inventory. Its companion manifest records the SHA-256 before and after replacing personal home paths and simulator host names. Use the export hash to check a downloaded record. The raw run files have the path prefix `server/runs/` inside the ZIP. The server launchers preserve the original container mount layout.

## Verify and replay

From this directory, verify the files you downloaded and then run the static checks. Extract the assets ZIP on a system that preserves Unix executable modes.

```sh
python3 verify_release.py /path/to/downloads
unzip /path/to/downloads/cham-reproduction-inputs.zip -d /path/to/assets
python3 reproduce.py --assets /path/to/assets --check-only
python3 analysis/network_application/reproduce_mnist.py check --assets /path/to/assets
```

Run [the frozen QEMU build and functional checks](README.md) and [the MNIST QEMU or gem5 entry points](MNIST_README.md) from the same directory. For gem5 preflight and measurement, point `--gem5` at the downloaded `gem5-cham-o3.opt` and make it executable with `chmod +x`. The Dockerfile documents the Ubuntu 24.04 dependencies. Run layers serially on memory-constrained hosts. The two simulator patches, source identities and upstream license are in [gem5](gem5/).

## Results

| Experiment | Evidence |
| --- | --- |
| Main 64×64, N=4096 HMVP | [Main comparison](MAIN_COMPARISON.md) and [machine-readable results](evidence/main_comparison.json). The 29.02× result uses the author's scalar-cycle equivalence condition documented with the historical scalar run. |
| MNIST three-layer comparison | [Baseline queue records](evidence/202612/comparison-points.json) and final implementation records for [64×784](evidence/202612/mnist-l1-final.json), [64×64](evidence/202612/mnist-l2-final.json), and [10×64](evidence/202612/mnist-l3-final.json). The final implementation's speedups over the per-layer scalar measurements are 48.86×, 50.18×, and 57.10×. The layers use independently encrypted activations. |
| Parameter and shape queue | [Accepted records](evidence/202612/comparison-points.json) and [terminal outcomes](evidence/202612/queue-completed.json). The repaired N=256 four-tier point is in the supplement summary, with the [base RVV acceptance record](evidence/202612/n256-base-rvv.json) retained separately. |
| December controls | [Four-tier N=256, direct-consumption ablation, and ten-call reuse summary](evidence/202612/supplement-summary.json), [frozen guest patch](evidence/202612/frozen-source-experiments.patch), and [39 MNIST sample checks](evidence/202612/mnist-functional-acceptance.json). |

The [December manuscript](../../../paper/draft7_single.tex) uses the accepted evaluation results above. The artifact includes the Ara-derived files needed by the frozen CHAM guest. Its manifest identifies the original Ara commit. The repository's Ara submodule tracks the public upstream baseline.
