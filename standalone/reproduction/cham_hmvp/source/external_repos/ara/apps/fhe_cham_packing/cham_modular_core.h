// Copyright 2026
// SPDX-License-Identifier: Apache-2.0

#ifndef CHAM_MODULAR_CORE_H
#define CHAM_MODULAR_CORE_H
#include <riscv_vector.h>
static inline __attribute__((always_inline)) vuint64m1_t cham_shoup_product(
    vuint64m1_t lhs,vuint64m1_t key,vuint64m1_t precon,vuint64m1_t q,size_t vl) {
    vuint64m1_t estimate=__riscv_vmulhu_vv_u64m1(lhs,precon,vl);
    vuint64m1_t low=__riscv_vmul_vv_u64m1(lhs,key,vl);
    vuint64m1_t multiple=__riscv_vmul_vv_u64m1(estimate,q,vl);
    vuint64m1_t product=__riscv_vsub_vv_u64m1(low,multiple,vl);
    return __riscv_vminu_vv_u64m1(product,__riscv_vsub_vv_u64m1(product,q,vl),vl);
}
static inline __attribute__((always_inline)) vuint64m1_t cham_shoup_product_vx(
    vuint64m1_t lhs,uint64_t key,uint64_t precon,uint64_t q,size_t vl) {
    vuint64m1_t estimate=__riscv_vmulhu_vx_u64m1(lhs,precon,vl);
    vuint64m1_t low=__riscv_vmul_vx_u64m1(lhs,key,vl);
    vuint64m1_t multiple=__riscv_vmul_vx_u64m1(estimate,q,vl);
    vuint64m1_t product=__riscv_vsub_vv_u64m1(low,multiple,vl);
    return __riscv_vminu_vv_u64m1(product,__riscv_vsub_vx_u64m1(product,q,vl),vl);
}
#endif
