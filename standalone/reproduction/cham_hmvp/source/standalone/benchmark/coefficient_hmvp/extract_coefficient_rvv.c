#include "extract_coefficient_rvv.h"

#include <riscv_vector.h>
#include <stddef.h>

static uint64_t g_extraction_calls = 0;
static uint64_t g_lift_calls = 0;

void extract_coefficient_rvv(const uint64_t* source, uint64_t* destination,
                             uint32_t N, uint32_t index, uint64_t modulus) {
    ++g_extraction_calls;
    const uint64_t ring_mask = (uint64_t)N - 1;
    const uint64_t source_base = (uint64_t)index + N;

    for (uint32_t offset = 0; offset < N;) {
        const size_t vl = __riscv_vsetvl_e64m1(N - offset);
        vuint64m1_t positions =
            __riscv_vadd_vx_u64m1(__riscv_vid_v_u64m1(vl), offset, vl);
        vuint64m1_t source_indices = __riscv_vand_vx_u64m1(
            __riscv_vrsub_vx_u64m1(positions, source_base, vl), ring_mask, vl);
        vuint64m1_t byte_offsets = __riscv_vsll_vx_u64m1(source_indices, 3, vl);
        vuint64m1_t values = __riscv_vloxei64_v_u64m1(source, byte_offsets, vl);

        // For i <= index, negate a[index-i] modulo q. Preserve zero rather
        // than materializing the non-canonical representative q.
        const vbool64_t nonzero = __riscv_vmsne_vx_u64m1_b64(values, 0, vl);
        vuint64m1_t negated = __riscv_vrsub_vx_u64m1(values, modulus, vl);
        const vuint64m1_t zeros = __riscv_vmv_v_x_u64m1(0, vl);
        negated = __riscv_vmerge_vvm_u64m1(zeros, negated, nonzero, vl);
        const vbool64_t negated_prefix =
            __riscv_vmsleu_vx_u64m1_b64(positions, index, vl);
        values = __riscv_vmerge_vvm_u64m1(values, negated, negated_prefix, vl);

        __riscv_vse64_v_u64m1(destination + offset, values, vl);
        offset += (uint32_t)vl;
    }
}

uint64_t coefficient_hmvp_rvv_extraction_calls(void) {
    return g_extraction_calls;
}

void lift_extracted_lwe_rvv(const uint64_t* source, uint64_t* destination,
                            uint32_t N, uint64_t modulus) {
    ++g_lift_calls;
    const uint64_t ring_mask = (uint64_t)N - 1;

    for (uint32_t offset = 0; offset < N;) {
        const size_t vl = __riscv_vsetvl_e64m1(N - offset);
        vuint64m1_t positions =
            __riscv_vadd_vx_u64m1(__riscv_vid_v_u64m1(vl), offset, vl);
        vuint64m1_t source_indices = __riscv_vand_vx_u64m1(
            __riscv_vrsub_vx_u64m1(positions, N, vl), ring_mask, vl);
        vuint64m1_t byte_offsets = __riscv_vsll_vx_u64m1(source_indices, 3, vl);
        vuint64m1_t values = __riscv_vloxei64_v_u64m1(source, byte_offsets, vl);

        const vbool64_t nonzero = __riscv_vmsne_vx_u64m1_b64(values, 0, vl);
        vuint64m1_t negated = __riscv_vrsub_vx_u64m1(values, modulus, vl);
        const vuint64m1_t zeros = __riscv_vmv_v_x_u64m1(0, vl);
        negated = __riscv_vmerge_vvm_u64m1(zeros, negated, nonzero, vl);
        const vbool64_t constant_coefficient =
            __riscv_vmseq_vx_u64m1_b64(positions, 0, vl);
        values =
            __riscv_vmerge_vvm_u64m1(values, negated, constant_coefficient, vl);

        __riscv_vse64_v_u64m1(destination + offset, values, vl);
        offset += (uint32_t)vl;
    }
}

uint64_t coefficient_hmvp_rvv_lift_calls(void) {
    return g_lift_calls;
}
