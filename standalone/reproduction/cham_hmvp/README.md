# CHAM/RVV paper reproduction

This directory is the Git entry point for the paper experiments. The frozen CHAM source closure, build recipe, test code, repaired gem5 model and normalized result records are tracked here. The live development source remains in its canonical directories.

## Main HMVP point

The main point is dense 64×64, N=4096, VLEN=512 on a single simulated O3 core. The archived scalar, NTT-only, base RVV and combined implementation have separate provenance. The 29.02× comparison uses the author's scalar-cycle equivalence condition. See [main comparison](MAIN_COMPARISON.md) and [figure and table coverage](PAPER_EVIDENCE.md).

Place the separately distributed payload in an asset directory using the relative paths in [ASSETS.json](ASSETS.json). The main functional replay needs only `inputs/fixture.bin`. Run inside this directory:

```sh
python3 reproduce.py --assets /path/to/assets --check-only
python3 reproduce.py --assets /path/to/assets
```

The second command rebuilds the frozen RVV programs and runs QEMU functional gates. It requires Ubuntu Clang/LLD 18, the RISC-V GNU 13 cross toolchain and sysroot, and qemu-riscv64-static. See [recipe.json](recipe.json) for exact commands and paths. It measures no gem5 cycles. The main four historical timing windows have separate simulator and workload identities. Their raw outputs are referenced by the archived manifests.

## MNIST

[MNIST_README.md](MNIST_README.md) describes the three independently verified layers and the one-layer timing entry. Use the frozen executable hash from [ASSETS.json](ASSETS.json). The gem5 repair and source commit are in [gem5](gem5). No large binaries, fixtures, build outputs or raw run logs are tracked. The asset manifest identifies the required bytes. The [December release](RELEASE.md) provides the assets, original measurement evidence and the complete MNIST comparison.

Launch at most one layer at a time on the tested WSL host. The accepted 10×64 execution took about 9.5 hours of wall time.
