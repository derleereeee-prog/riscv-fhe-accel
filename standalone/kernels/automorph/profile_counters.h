#pragma once
#ifdef PROFILE_CYCLES

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

static inline uint64_t _prof_rdcycle() {
    uint64_t v;
    __asm__ volatile ("rdcycle %0" : "=r"(v));
    return v;
}

/* Defined in bench_ks_profile.cpp; accumulated during timed region */
extern uint64_t g_prof_automorph;
extern uint64_t g_prof_ntt;
extern uint64_t g_prof_barrett;
extern uint64_t g_prof_decomp;
extern uint64_t g_prof_switch_crt;      /* ApproxSwitchCRTBasis (UP + DOWN) */
extern uint64_t g_prof_barrett_scalar;  /* scalar Barrett in ApproxModDown  */
extern uint64_t g_prof_modadd;          /* ModAdd + ModSub                  */
extern uint64_t g_prof_precompute_core; /* EvalKeySwitchPrecomputeCore total */
extern uint64_t g_prof_ks_core_ext;    /* EvalFastKeySwitchCoreExt total    */
extern uint64_t g_prof_ks_moddown;     /* 2× ApproxModDown inside EvalFastKeySwitchCore */

/*
 * MatVec workload ledger -----------------------------------------------------
 *
 * The legacy counters above are intentionally kept: they make the historical
 * single-EvalRotate profile reproducible.  The arrays below add a second
 * dimension: the BSGS phase active when a leaf function is entered.  This
 * makes it possible to attribute exactly one real MatVec invocation without
 * multiplying unrelated standalone microbenchmarks.
 */
typedef enum {
    PROF_PHASE_NONE = 0,
    PROF_PHASE_BABY_ROTATE,
    PROF_PHASE_INNER_MUL,
    PROF_PHASE_INNER_ADD,
    PROF_PHASE_GIANT_ROTATE,
    PROF_PHASE_GIANT_ADD,
    PROF_PHASE_COUNT
} prof_phase_t;

typedef enum {
    PROF_LEAF_AUTOMORPH = 0,
    PROF_LEAF_NTT_FWD,
    PROF_LEAF_NTT_INV,
    PROF_LEAF_BARRETT_VV,
    PROF_LEAF_BARRETT_SCALAR,
    /* ApproxSwitchCRTBasis = input normalization + Q-to-P MAC/reduction. */
    PROF_LEAF_SWITCH_CRT_NORMALIZE,
    PROF_LEAF_SWITCH_CRT_MAC_REDUCE,
    /* Top-level EvalAdd: OpenFHE may inline its tower arithmetic, so record
     * the real composite call even when no injected ModAdd symbol is crossed. */
    PROF_LEAF_EVALADD_COMPOSITE,
    PROF_LEAF_MODADD,
    PROF_LEAF_MODSUB,
    PROF_LEAF_COUNT
} prof_leaf_t;

typedef enum {
    PROF_PARENT_PRECOMPUTE_CORE = 0,
    PROF_PARENT_FASTKS_CORE_EXT,
    PROF_PARENT_FASTKS_MAC,
    PROF_PARENT_APPROX_MODDOWN,
    PROF_PARENT_MODDOWN_P_PREP,
    PROF_PARENT_MODDOWN_Q_COMBINE,
    PROF_PARENT_FASTKS_CORE,
    PROF_PARENT_COUNT
} prof_parent_t;

typedef struct {
    uint64_t leaf_cycles;
    uint64_t parent_cycles;
    uint64_t parent_leaf_descendant_cycles;
} prof_leaf_snapshot_t;

/* Defined by benchmark/profile_runtime.cpp and shared by every profiled leaf. */
extern uint32_t g_prof_active_phase;
extern uint64_t g_prof_phase_cycles[PROF_PHASE_COUNT];
extern uint64_t g_prof_phase_calls[PROF_PHASE_COUNT];
extern uint64_t g_prof_leaf_cycles[PROF_PHASE_COUNT][PROF_LEAF_COUNT];
extern uint64_t g_prof_leaf_calls[PROF_PHASE_COUNT][PROF_LEAF_COUNT];
extern uint64_t g_prof_leaf_elements[PROF_PHASE_COUNT][PROF_LEAF_COUNT];
extern uint64_t g_prof_parent_inclusive[PROF_PHASE_COUNT][PROF_PARENT_COUNT];
extern uint64_t g_prof_parent_exclusive[PROF_PHASE_COUNT][PROF_PARENT_COUNT];
extern uint64_t g_prof_parent_calls[PROF_PHASE_COUNT][PROF_PARENT_COUNT];
/* Sum of all leaf cycles contained in each recorded parent.  It prevents
 * subtracting the same leaf both directly and through a nested parent. */
extern uint64_t g_prof_parent_leaf_descendant[PROF_PHASE_COUNT][PROF_PARENT_COUNT];

void prof_reset_ledger(void);

static inline uint64_t prof_current_leaf_cycles(void) {
    uint64_t total = 0;
    const uint32_t phase = g_prof_active_phase;
    if (phase == PROF_PHASE_NONE || phase >= PROF_PHASE_COUNT)
        return 0;
    for (uint32_t leaf = 0; leaf < PROF_LEAF_COUNT; ++leaf)
        total += g_prof_leaf_cycles[phase][leaf];
    return total;
}

static inline uint64_t prof_current_parent_cycles(void) {
    uint64_t total = 0;
    const uint32_t phase = g_prof_active_phase;
    if (phase == PROF_PHASE_NONE || phase >= PROF_PHASE_COUNT)
        return 0;
    for (uint32_t parent = 0; parent < PROF_PARENT_COUNT; ++parent)
        total += g_prof_parent_inclusive[phase][parent];
    return total;
}

static inline uint64_t prof_current_parent_leaf_descendant_cycles(void) {
    uint64_t total = 0;
    const uint32_t phase = g_prof_active_phase;
    if (phase == PROF_PHASE_NONE || phase >= PROF_PHASE_COUNT)
        return 0;
    for (uint32_t parent = 0; parent < PROF_PARENT_COUNT; ++parent)
        total += g_prof_parent_leaf_descendant[phase][parent];
    return total;
}

static inline prof_leaf_snapshot_t prof_leaf_snapshot(void) {
    prof_leaf_snapshot_t snapshot = {
        prof_current_leaf_cycles(),
        prof_current_parent_cycles(),
        prof_current_parent_leaf_descendant_cycles(),
    };
    return snapshot;
}

static inline void prof_record_phase(prof_phase_t phase, uint64_t cycles) {
    if (phase == PROF_PHASE_NONE || phase >= PROF_PHASE_COUNT)
        return;
    g_prof_phase_cycles[phase] += cycles;
    g_prof_phase_calls[phase] += 1;
}

/* `elements` is the natural work unit of the leaf: coefficients for most
 * leaves and coefficient-products for ApproxSwitchCRT.  It is not summed
 * across leaf kinds; it is a per-row normalizer in the final ledger. */
static inline void prof_record_leaf(prof_leaf_t leaf, uint64_t cycles,
                                    uint64_t elements) {
    const uint32_t phase = g_prof_active_phase;
    if (phase == PROF_PHASE_NONE || phase >= PROF_PHASE_COUNT ||
        leaf >= PROF_LEAF_COUNT)
        return;
    g_prof_leaf_cycles[phase][leaf] += cycles;
    g_prof_leaf_calls[phase][leaf] += 1;
    g_prof_leaf_elements[phase][leaf] += elements;
}

static inline void prof_record_parent(prof_parent_t parent, uint64_t cycles,
                                      prof_leaf_snapshot_t snapshot) {
    const uint32_t phase = g_prof_active_phase;
    if (phase == PROF_PHASE_NONE || phase >= PROF_PHASE_COUNT ||
        parent >= PROF_PARENT_COUNT)
        return;
    const uint64_t leaf_children = prof_current_leaf_cycles() - snapshot.leaf_cycles;
    const uint64_t parent_children = prof_current_parent_cycles() - snapshot.parent_cycles;
    const uint64_t parent_leaf_children =
        prof_current_parent_leaf_descendant_cycles() - snapshot.parent_leaf_descendant_cycles;
    /* Leaves nested below a child parent occur in both quantities above; take
     * their union before deriving this parent's self time. */
    const uint64_t children = (parent_children > parent_leaf_children)
        ? leaf_children + parent_children - parent_leaf_children
        : leaf_children;
    g_prof_parent_inclusive[phase][parent] += cycles;
    g_prof_parent_exclusive[phase][parent] +=
        (cycles > children) ? (cycles - children) : 0;
    g_prof_parent_calls[phase][parent] += 1;
    g_prof_parent_leaf_descendant[phase][parent] += leaf_children;
}

#define PROF_WRAP(acc, expr) do {          \
    uint64_t _t0 = _prof_rdcycle();        \
    (expr);                                \
    (acc) += _prof_rdcycle() - _t0;       \
} while (0)

#ifdef __cplusplus
}
#endif

#endif /* PROFILE_CYCLES */
