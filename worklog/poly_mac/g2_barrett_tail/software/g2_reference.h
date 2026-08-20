#ifndef G2_REFERENCE_H
#define G2_REFERENCE_H

#include <stdint.h>

typedef struct {
  uint64_t q;
  uint64_t mu;
  int n_shift;
  int n7;
} g2_barrett_params_t;

uint64_t g2_barrett_tail(uint64_t lo_ab, uint64_t qest, uint64_t q);
uint64_t g2_barrett_intermediates(uint64_t a, uint64_t b,
                                  const g2_barrett_params_t *p,
                                  uint64_t *lo_ab_out,
                                  uint64_t *qest_out);
void g2_make_params(uint64_t q, g2_barrett_params_t *p);

#endif
