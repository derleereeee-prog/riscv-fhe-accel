# Pre-Extension Hardware Benchmark Inventory

Date: 2026-07-08

This document is about the benchmark needed before an ISA/hardware extension.

It is not a request to rerun the previous software-only gem5 experiments. Those results already exist in the project reports. The question here is different:

> Before adding a new ISA/hardware extension, what is the original RVV hardware baseline?

## Correct Baseline Definition

For an ISA-extension study, the "pre-extension baseline" should be an unmodified RVV hardware implementation.

That means:

- same RTL/microarchitecture before and after the extension,
- same workload or kernel,
- same toolchain and run flow,
- cycles/performance measured on the unmodified hardware,
- area/timing/power characterized for the unmodified hardware,
- then compare against the modified version.

The old gem5 software results are still useful, but only for selecting which kernels matter. They are not by themselves the hardware baseline.

## Roles Of Existing Platforms

| Platform | Role In This Stage | What It Can Prove | What It Cannot Prove |
|---|---|---|---|
| Existing gem5 Rodrigues-compatible RVV setup | Workload evidence and quick sensitivity only | Which FHE kernels are hot in our current RVV software stack | RTL area, timing, real RVV datapath bottlenecks |
| Ara2 / `external_repos/ara` | Main candidate for unmodified RVV hardware baseline | How a real RVV 1.0 vector coprocessor behaves before extension | Exact Xuantie behavior; direct compatibility with all OpenFHE binaries without porting |
| DUTH `RISC-V-Vector-Processor` | Topic-specific permutation RTL reference | How a dedicated RVV permutation unit can be implemented and costed | General full-system RVV baseline for our FHE workloads |
| Xuantie public material | Industry motivation | RVV appears in real edge/embedded commercial cores | Reproducible RTL/PPA baseline |

## Main Hardware Baseline Candidate

The main candidate should be Ara2, not gem5.

Reason:

- RVV 1.0 support.
- Public RTL.
- Lane-based vector coprocessor structure.
- Configurable 2/4/8/16 lane setups.
- Existing simulation flow.
- Existing PPA discussion in the Ara2 paper.

The likely starting configuration should be:

| Choice | Reason |
|---|---|
| Ara2 2-lane | Better edge/area story; smaller RTL simulation cost. |
| Ara2 4-lane | Default Ara config; closer to published/default flow. |

We should not decide between 2-lane and 4-lane by taste. First read Ara's build/run flow and see which configuration is actually practical to simulate and benchmark.

## What Counts As A Hardware Benchmark

A useful pre-extension hardware benchmark should produce at least one of:

- cycle count on the unmodified RTL model,
- instruction latency/throughput for relevant RVV instructions,
- RTL area/timing for the unmodified design,
- activity/power if the flow is available,
- a microarchitectural bottleneck observation tied to a real hardware block.

For Ara2, this may mean:

- RTL simulation with Verilator/ModelSim for small kernels,
- ideal dispatcher mode for vector-only traces,
- existing Ara apps or `rvv-bench`,
- later, a ported FHE microkernel.

## Workloads To Bring To Hardware

Existing software work tells us which kernels matter. The first hardware benchmarks should be small kernels, not full OpenFHE.

| Candidate Kernel | Why It Matters | RVV Feature | Likely Hardware Block |
|---|---|---|---|
| Barrett / modular multiply | NTT, keyswitch, TFHE all use modular arithmetic | `vmul`, `vmulhu`, shifts, subtract/compare | lane ALU / multiplier path |
| Automorphism row permutation microkernel | Rotation and key switching need automorphism | `vrgather`, indexed load/store patterns | SLDU/permutation path + VLSU |
| NTT butterfly microkernel | Dominant in CKKS/TFHE | unit-stride loads/stores, multiply/reduction | lanes + VLSU |
| Strided/indexed memory microbench | Automorphism and layout transforms stress memory movement | `vlse/vsse/vloxei/vsoxei` | VLSU/address generation/cache |
| RVV permutation instruction microbench | Directly related to DUTH paper and Ara SLDU | `vrgather`, `vslide`, `vcompress` | SLDU/permutation unit |

Full OpenFHE `EvalRotate` or MatVec should not be the first Ara2 benchmark. It is too large and too software-stack dependent. It belongs later, after the RTL flow and microkernels are understood.

## First Concrete Task

The next step is not to rerun old gem5 results.

The next step is to establish whether Ara2 can run a minimal RVV benchmark in the unmodified hardware flow.

Minimum bring-up checklist:

1. Read Ara README, dependency file, and app build flow.
2. Initialize only the required submodules/dependencies if necessary.
3. Build or identify a simple existing Ara RVV app, such as `hello_world`, `rvv-bench`, or a vector add/permutation example.
4. Run it in the unmodified Ara simulation flow.
5. Record:
   - Ara config used,
   - lane count,
   - VLEN,
   - simulator backend,
   - cycle output or available performance counter,
   - whether ideal dispatcher mode is used.

Only after this bring-up should we port an FHE microkernel.

## Relationship To Existing Software Results

Existing reports are not wasted. They answer a different question:

- Which FHE kernels matter?
- Which operations did handwritten RVV accelerate?
- Where do shuffle/permutation/memory patterns appear?
- Which kernels are worth porting to RTL first?

Use them as workload-selection evidence, not as the hardware baseline.

Important existing evidence:

- `automorph/automorph_rvv.c` uses `vloxei64 + vrgather + vsoxei64`.
- `automorph/rvv_internals.md` already explains gather/scatter and row permutation behavior.
- NTT reports show layout and strided-store issues.
- Barrett reports show modular multiplication is already a core arithmetic kernel.

## Ara2 Study Questions Before Running FHE

Before porting kernels, answer these from Ara2 RTL/docs:

1. What is the supported app/toolchain path for RVV 1.0 code?
2. Which Ara configuration is easiest to simulate: 2-lane or 4-lane?
3. Does Ara's `rvv-bench` include `vrgather`, `vslide`, indexed load/store, or multiply tests?
4. How are cycles reported in Ara simulation?
5. Can ideal dispatcher mode isolate vector-unit behavior from CVA6 frontend behavior?
6. Does the default simulation flow expose VCD/FST traces for later power/activity?

## DUTH Permutation Unit Role

The DUTH repository should not replace Ara2 as the main hardware baseline.

Its role is:

- study how a unified permutation unit implements `vrgather`, `vslide`, and `vcompress`,
- compare the idea to Ara2's SLDU/permutation path,
- use the paper's 1.5% area-overhead result as related-work evidence,
- maybe later prototype a similar idea inside a selected RVV baseline.

## Immediate Output We Need

The next useful document should be:

`hardware_baseline/ARA2_BRINGUP_PLAN.md`

It should answer:

- what exact Ara2 commands need to run,
- what dependencies/submodules are required,
- what benchmark is the first unmodified hardware baseline,
- where outputs are saved,
- what counts as success or failure.

Only after that should we run anything.
