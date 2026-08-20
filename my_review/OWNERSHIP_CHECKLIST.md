# Project Ownership Checklist

Purpose: track what I can explain, locate, modify, and verify without relying on AI to fill the gaps.

Legend:

- [ ] Red: I cannot explain it yet.
- [~] Yellow: I roughly understand it, but cannot modify or verify it reliably.
- [x] Green: I can explain, locate, modify, and verify it.

## 1. Algorithm

### CKKS Data Model

- [ ] Explain what a CKKS slot is.
- [ ] Explain why `N=4096` ring coefficients are not the same thing as slots.
- [ ] Explain the relation between `Encode`, polynomial representation, `Encrypt`, `Decrypt`, and `Decode`.
- [ ] Explain what data lives in ciphertext components such as `c0` and `c1`.

### MatVec Algorithm

- [ ] Explain why packed CKKS MatVec needs rotations.
- [ ] Explain why matrix-vector multiplication is rewritten using diagonals.
- [ ] Explain the difference between naive diagonal MatVec and BSGS MatVec.
- [ ] Explain what baby steps and giant steps mean in this project.
- [ ] Derive the operation count for `n=64`, `baby=8`, `giant=8`.

### FHE Operations

- [ ] Explain what `EvalAdd` does at the ciphertext/polynomial level.
- [ ] Explain what `EvalMult(ct, pt)` does and why it is cheaper than `EvalMult(ct, ct)`.
- [ ] Explain what `EvalRotate` contributes to MatVec.
- [ ] Explain why rotation involves key switching.
- [ ] Explain what `Rescale` or `ModDown` changes in CKKS.

### Primitive Kernels

- [ ] Explain what NTT input/output representations are.
- [ ] Explain why NTT is used before polynomial multiplication.
- [ ] Explain modular multiplication and Barrett reduction.
- [ ] Explain modular addition and accumulation.
- [ ] Explain decomposition in key switching.
- [ ] Explain ModDown/basis reduction at a high level.

## 2. Software

### Benchmark Entry Points

- [ ] Locate `bench_matvec`.
- [ ] Locate `bench_pmul`.
- [ ] Locate `bench_rotate` or `bench_blindrotate`.
- [ ] Locate `bench_add`.
- [ ] Explain what each benchmark measures.
- [ ] Explain what each benchmark excludes from the timed region.

### MatVec Code Path

- [ ] Locate `bsgs_matvec`.
- [ ] Explain the timed region of `bench_matvec`.
- [ ] Identify where plaintext diagonals are created.
- [ ] Identify where the input vector is encrypted.
- [ ] Identify the OpenFHE calls inside `bsgs_matvec`.
- [ ] Explain why `bench_matvec` measures a composed workload, not a single kernel.

### RVV Acceleration

- [ ] Locate the RVV intrinsic implementation for modular multiplication.
- [ ] Locate the RVV intrinsic implementation for modular addition.
- [ ] Locate the RVV intrinsic implementation for NTT or NTT-like kernels.
- [ ] Locate the RVV intrinsic implementation for ModDown or key-switch-related kernels.
- [ ] Explain which OpenFHE path each RVV kernel affects.
- [ ] Explain whether each speedup comes from vector parallelism, memory access, reduced instruction count, or dataflow changes.

### Verification

- [ ] Identify correctness checks in `bench_add`.
- [ ] Identify correctness checks in `bench_pmul`.
- [ ] Identify correctness checks in `bench_rotate`.
- [ ] Identify whether `bench_matvec` checks decrypted output correctness.
- [ ] Design one test that catches wrong slot rotation.
- [ ] Design one test that catches wrong modular multiplication.
- [ ] Design one test that catches benchmark timing the wrong region.

## 3. Hardware

### Baseline

- [ ] Explain what hardware/software platform is being measured.
- [ ] Explain the difference between purescalar, auto-vectorized, and RVV builds.
- [ ] Explain the difference between gem5 results and Ara results.
- [ ] Explain why a leaf kernel speedup is not equal to full MatVec speedup.

### Profiling And Bottlenecks

- [ ] Identify the measured cycle cost of `EvalAdd`.
- [ ] Identify the measured cycle cost of `EvalMult(ct, pt)`.
- [ ] Identify the measured cycle cost of `EvalRotate`.
- [ ] Identify the measured cycle cost of `bench_matvec`.
- [ ] Explain which operation dominates MatVec under current measurements.
- [ ] Explain which part of key switching remains expensive after RVV.

### ISA Extension Gate

- [ ] State the software profiling evidence for a candidate operation.
- [ ] State the exact operation semantics that a new instruction would implement.
- [ ] State operands, outputs, and hidden state if any.
- [ ] Explain how software would call the instruction.
- [ ] Explain how hardware correctness would be tested.
- [ ] Estimate the Amdahl upper bound for the candidate.
- [ ] Explain why this operation is better for hardware than continued software RVV optimization.

### RTL And Validation

- [ ] Identify the current RTL candidate module, if any.
- [ ] Identify its software reference model.
- [ ] Identify its test vectors.
- [ ] Explain what would count as a passing hardware test.
- [ ] Explain what would not be proven by a passing RTL simulation.

## Current Working Notes

- [~] `bench_matvec` is the overall MatVec benchmark.
- [~] `bench_pmul` measures `EvalMult(ct, pt)`.
- [~] `bench_add` measures `EvalAdd`.
- [ ] Clarify whether `bench_blindrotate` or `bench_rotate` is the relevant CKKS rotation benchmark for this project path.
- [~] MatVec uses rotations to align packed slots for diagonal multiplication and accumulation.
- [~] `bsgs_matvec` is a benchmark-local function/lambda, not an OpenFHE API.
