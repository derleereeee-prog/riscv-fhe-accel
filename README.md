# RISC-V RVV homomorphic matrix–vector multiplication

This repository provides research code and measurement evidence for CHAM homomorphic matrix–vector multiplication on standard RISC-V RVV. The December evaluation includes the 64×64 HMVP comparison, MNIST linear layers, a matched N=256 comparison, and controls for transform consumption and prepared-state reuse.

- [Reproduce the experiments](standalone/reproduction/cham_hmvp/RELEASE.md) to verify the downloads, replay the functional checks, or run a gem5 layer.
- [Download inputs, server evidence, and the frozen simulators](https://github.com/derleereeee-prog/riscv-fhe-accel/releases/tag/cham-reproduction-2026-12-09).
- [Read the December manuscript source](paper/draft7_single.tex).
- [Project handoff](PROJECT_HANDOFF.md) and [project index](PROJECT_INDEX.md) document the development checkout.
