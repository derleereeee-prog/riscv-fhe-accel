# pmul

RVV-accelerated polynomial multiplication primitives for OpenFHE.

## Active files

| File | Role |
|------|------|
| `barrett_rvv.c` | **OpenFHE integration** — vector×vector Barrett modmul, injected into `mubintvecnat.h` `ModMulNoCheckEq(NativeVectorT&)` |
| `barrett_scalar_rvv.c` | **OpenFHE integration** — vector×scalar Barrett modmul, injected into `mubintvecnat.h` `ModMulEq(IntegerType)` (ApproxModDown) |
| `barrett_rvv.h` | Declarations for both barrett_mul_rvv_u64m1 and barrett_mul_scalar_rvv_u64m1 |
| `modadd_rvv.c` | **OpenFHE integration** — vector modadd + modsub, injected into `poly-impl.h` `operator+=` / `operator-=` |
| `modadd_rvv.h` | Declarations for modadd_rvv_u64 / modsub_rvv_u64 |
| `poly_mac_rvv.c` | **In progress** — BSGS baby-step MAC (`poly_mac_rvv`) |
| `bench_barrett.c` | Standalone Barrett benchmark |
| `bench_poly_mac.c` | Standalone poly MAC benchmark |

## Backup files

| File | Why backed up |
|------|---------------|
| `barrett_scalar_backup.c` | Scalar reference for Barrett (same symbol, no vector instructions) |
| `test_barrett_rvv_backup.c` | Early correctness + benchmark test, superseded by bench_barrett.c |
| `test_mulhu_backup.c` | One-off vmulhu correctness check |

## Integration

| 函数 | 注入文件 | 注入点 |
|------|---------|--------|
| `barrett_mul_rvv_u64m1` | `mubintvecnat.h` | `ModMulNoCheckEq(NativeVectorT&)` (inline) |
| `barrett_mul_scalar_rvv_u64m1` | `mubintvecnat.h` | `ModMulEq(IntegerType)` (inline, 原在 .a 中) |
| `modadd_rvv_u64` | `poly-impl.h` | `PolyImpl::operator+=` |
| `modsub_rvv_u64` | `poly-impl.h` | `PolyImpl::operator-=` |

gem5 实测结果（N=4096）：
- Barrett VV：~665K cycles（EvalRotate 占 9.6%）
- Barrett scalar：517K cycles 节省（EvalRotate 7.32M → 6.81M，1.85× → 1.99×）
- ModAdd（EvalAdd）：scalar 639K / RVV 159K，加速比 4.01×
