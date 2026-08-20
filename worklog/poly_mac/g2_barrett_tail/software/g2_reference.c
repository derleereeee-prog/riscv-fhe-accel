#include "g2_reference.h"

static unsigned g2_msb64(uint64_t x) {
  return x == 0 ? 0U : 64U - (unsigned)__builtin_clzll(x);
}

void g2_make_params(uint64_t q, g2_barrett_params_t *p) {
  unsigned msb = g2_msb64(q);
  unsigned mu_shift = 2U * msb + 3U;
  p->q = q;
  p->mu = (uint64_t)(((__uint128_t)1 << mu_shift) / q);
  p->n_shift = (int)msb - 2;
  p->n7 = p->n_shift + 7;
}

uint64_t g2_barrett_tail(uint64_t lo_ab, uint64_t qest, uint64_t q) {
  uint64_t q_rnd = (uint64_t)((__uint128_t)qest * q);
  uint64_t res = lo_ab - q_rnd;
  if (res >= q) res -= q;
  if (res >= q) res -= q;
  return res;
}

uint64_t g2_barrett_intermediates(uint64_t a, uint64_t b,
                                  const g2_barrett_params_t *p,
                                  uint64_t *lo_ab_out,
                                  uint64_t *qest_out) {
  __uint128_t ab = (__uint128_t)a * b;
  uint64_t lo_ab = (uint64_t)ab;
  uint64_t hi_ab = (uint64_t)(ab >> 64);
  uint64_t x1 = (lo_ab >> p->n_shift) |
                (hi_ab << (64 - p->n_shift));

  __uint128_t x1mu = (__uint128_t)x1 * p->mu;
  uint64_t lo2 = (uint64_t)x1mu;
  uint64_t hi2 = (uint64_t)(x1mu >> 64);
  uint64_t qest;
  if (p->n7 < 64) {
    qest = (lo2 >> p->n7) | (hi2 << (64 - p->n7));
  } else {
    qest = hi2 >> (p->n7 - 64);
  }

  if (lo_ab_out) *lo_ab_out = lo_ab;
  if (qest_out) *qest_out = qest;
  return g2_barrett_tail(lo_ab, qest, p->q);
}
