#ifndef PUBLIC_CHAM_ARA_PROFILE_H
#define PUBLIC_CHAM_ARA_PROFILE_H
#include <stdint.h>
#ifdef PUBLIC_CHAM_ARA_PROFILE
typedef struct { uint64_t cycle, kind; } public_cham_profile_event;
extern public_cham_profile_event public_cham_profile_events[256];
extern uint64_t public_cham_profile_count;
static inline uint64_t public_cham_profile_clock(void) {
    uint64_t cycle;
    __asm__ volatile("csrr %0, cycle" : "=r"(cycle) :: "memory");
    return cycle;
}
static inline void public_cham_profile_mark(uint64_t kind) {
    uint64_t cycle=public_cham_profile_clock();
    uint64_t index=public_cham_profile_count++;
    if (index<256) public_cham_profile_events[index]=(public_cham_profile_event){cycle,kind};
}
#define CHAM_PROFILE_MARK(kind) public_cham_profile_mark(kind)
#else
#define CHAM_PROFILE_MARK(kind) ((void)0)
#endif
#endif
