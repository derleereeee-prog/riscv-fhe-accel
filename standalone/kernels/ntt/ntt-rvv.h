#ifndef NTT_RVV
#define NTT_RVV

#include <stdint.h>

void ntt_korn_lambiote_vector(
    const uint32_t p, uint32_t t, uint32_t logt, const uint64_t modulus, uint64_t *element,
    const uint64_t *rootOfUnityTable, const uint64_t *preconRootOfUnityTable);

void intt_pease_vector_mulh(
    const uint32_t p, const uint64_t modulus, uint64_t *element,
    const uint64_t *rootOfUnityInverseTable,
    const uint64_t *preconRootOfUnityInverseTable,
    const uint64_t cycloOrderInv, const uint64_t preconCycloOrderInv);

void free_ntts_mem();

/* Saved twiddle tables from first NTT call (set by ntt_korn_lambiote_vector) */
extern const uint64_t *g_ntt_root_table;
extern const uint64_t *g_ntt_precon_table;
extern const uint64_t *g_intt_root_table;
extern const uint64_t *g_intt_precon_table;
extern uint64_t        g_ntt_modulus;
extern uint32_t        g_ntt_N;

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Batch forward NTT: process B=8 independent NTT(N) simultaneously.
 * Data layout (interleaved): batch[j*8 + b] = coefficient j of polynomial b.
 * Uses unit-stride loads/stores — no strided access.
 * Requires g_ntt_root_table, g_ntt_precon_table, g_ntt_modulus, g_ntt_N set.
 */
void batch_ntt8_forward_rvv(uint64_t *batch, uint32_t N, uint64_t Q,
                             const uint64_t *W, const uint64_t *Wp);

void batch_ntt8_inverse_rvv(uint64_t *batch, uint32_t N, uint64_t Q,
                             const uint64_t *Wi, const uint64_t *Wip,
                             uint64_t cycloOrderInv, uint64_t preconCycloOrderInv);

/*
 * J-dimension vectorized NTT: standard DIT (forward) / GS DIF (inverse).
 * Single polynomial, normal (non-interleaved) memory layout.
 * All loads/stores are unit-stride for m >= vl=8 stages.
 * vl degrades to m for m=1,2,4 (partial vector / scalar).
 * Twiddle indexing: W[m+j], same as OpenFHE/Korn-Lambiote.
 */
void ntt_j_vec_forward_rvv(uint64_t *data, uint32_t N, uint64_t Q,
                            const uint64_t *W, const uint64_t *Wp);

void ntt_j_vec_inverse_rvv(uint64_t *data, uint32_t N, uint64_t Q,
                            const uint64_t *Wi, const uint64_t *Wip,
                            uint64_t cycloInv, uint64_t preconCycloInv);

#ifdef __cplusplus
}
#endif

#endif
