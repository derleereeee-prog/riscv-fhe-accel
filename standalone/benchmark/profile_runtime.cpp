// Shared storage for the phase-aware OpenFHE/gem5 profiling ledger.
// This file is linked only into PROFILE_CYCLES benchmark binaries.

#include "profile_counters.h"

#ifdef PROFILE_CYCLES
#include <cstring>

extern "C" {

uint32_t g_prof_active_phase = PROF_PHASE_NONE;
uint64_t g_prof_phase_cycles[PROF_PHASE_COUNT] = {};
uint64_t g_prof_phase_calls[PROF_PHASE_COUNT] = {};
uint64_t g_prof_leaf_cycles[PROF_PHASE_COUNT][PROF_LEAF_COUNT] = {};
uint64_t g_prof_leaf_calls[PROF_PHASE_COUNT][PROF_LEAF_COUNT] = {};
uint64_t g_prof_leaf_elements[PROF_PHASE_COUNT][PROF_LEAF_COUNT] = {};
uint64_t g_prof_parent_inclusive[PROF_PHASE_COUNT][PROF_PARENT_COUNT] = {};
uint64_t g_prof_parent_exclusive[PROF_PHASE_COUNT][PROF_PARENT_COUNT] = {};
uint64_t g_prof_parent_calls[PROF_PHASE_COUNT][PROF_PARENT_COUNT] = {};
uint64_t g_prof_parent_leaf_descendant[PROF_PHASE_COUNT][PROF_PARENT_COUNT] = {};

void prof_reset_ledger(void) {
    g_prof_active_phase = PROF_PHASE_NONE;
    std::memset(g_prof_phase_cycles, 0, sizeof(g_prof_phase_cycles));
    std::memset(g_prof_phase_calls, 0, sizeof(g_prof_phase_calls));
    std::memset(g_prof_leaf_cycles, 0, sizeof(g_prof_leaf_cycles));
    std::memset(g_prof_leaf_calls, 0, sizeof(g_prof_leaf_calls));
    std::memset(g_prof_leaf_elements, 0, sizeof(g_prof_leaf_elements));
    std::memset(g_prof_parent_inclusive, 0, sizeof(g_prof_parent_inclusive));
    std::memset(g_prof_parent_exclusive, 0, sizeof(g_prof_parent_exclusive));
    std::memset(g_prof_parent_calls, 0, sizeof(g_prof_parent_calls));
    std::memset(g_prof_parent_leaf_descendant, 0, sizeof(g_prof_parent_leaf_descendant));
}

}  // extern "C"
#endif
