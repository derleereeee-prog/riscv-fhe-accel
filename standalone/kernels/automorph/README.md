# automorph

RVV-accelerated automorphism transform for OpenFHE CKKS EvalRotate.

## Active files

| File | Role |
|------|------|
| `automorph_precomp_rvv.c` | **OpenFHE integration** — uses precomp table from `PrecomputeAutoMap`, `vloxei32+vse64`, LMUL=m2 |
| `automorph_rvv.c` | **Standalone benchmark** — 2D HFAuto decomposition, ~32.7× vs scalar at N=4096 |
| `automorph_scalar.c` | Scalar reference / correctness oracle |
| `automorph.h` | All declarations |
| `bench_automorph.c` | Standalone benchmark driver (scalar vs automorph_rvv) |

## Backup files

| File | Why backed up |
|------|---------------|
| `automorph_naive_rvv_backup.c` | Superseded by precomp_rvv; uses brute-force mod_inverse |
| `automorph_rvv_stride_backup.c` | Same algorithm as automorph_rvv but with gem5 vsse64 bug at N=4096 |

## Integration

`poly-impl.h` in `openfhe-install` injects `automorph_precomp_rvv` into `AutomorphismTransform(k, precomp)`.
Benchmark result: ~525K cycles at N=4096 (7.2% of EvalRotate total).
