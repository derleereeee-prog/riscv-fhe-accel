#include "g2_reference.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

static uint64_t mix64(uint64_t x) {
  x ^= x >> 30;
  x *= 0xbf58476d1ce4e5b9ULL;
  x ^= x >> 27;
  x *= 0x94d049bb133111ebULL;
  return x ^ (x >> 31);
}

static uint64_t oracle(uint64_t a, uint64_t b, uint64_t q) {
  return (uint64_t)(((__uint128_t)a * b) % q);
}

static int check_q(uint64_t q, unsigned samples) {
  g2_barrett_params_t p;
  g2_make_params(q, &p);
  for (unsigned i = 0; i < samples; ++i) {
    uint64_t a = mix64((uint64_t)i * 0x9e3779b97f4a7c15ULL) % q;
    uint64_t b = mix64((uint64_t)i * 0xd1b54a32d192ed03ULL + 7) % q;
    uint64_t got = g2_barrett_intermediates(a, b, &p, NULL, NULL);
    uint64_t want = oracle(a, b, q);
    if (got != want) {
      fprintf(stderr, "mismatch q=%" PRIu64 " i=%u a=%" PRIu64
                      " b=%" PRIu64 " got=%" PRIu64 " want=%" PRIu64 "\n",
              q, i, a, b, got, want);
      return 0;
    }
  }

  uint64_t edges[] = {0, 1, 2, q - 2, q - 1};
  for (unsigned i = 0; i < sizeof(edges) / sizeof(edges[0]); ++i) {
    for (unsigned j = 0; j < sizeof(edges) / sizeof(edges[0]); ++j) {
      uint64_t got = g2_barrett_intermediates(edges[i], edges[j], &p,
                                              NULL, NULL);
      uint64_t want = oracle(edges[i], edges[j], q);
      if (got != want) {
        fprintf(stderr, "edge mismatch q=%" PRIu64 " a=%" PRIu64
                        " b=%" PRIu64 " got=%" PRIu64 " want=%" PRIu64 "\n",
                q, edges[i], edges[j], got, want);
        return 0;
      }
    }
  }
  printf("PASS q=%" PRIu64 " msb=%u n_shift=%d n7=%d\n",
         q, 64U - (unsigned)__builtin_clzll(q), p.n_shift, p.n7);
  return 1;
}

int main(void) {
  const uint64_t qs[] = {
      (1ULL << 50) - 27,
      (1ULL << 51) - 21,
      (1ULL << 60) - 93,
      1152921504606830593ULL,
      1125899907145729ULL,
      1152921504606748673ULL,
  };
  int ok = 1;
  for (unsigned i = 0; i < sizeof(qs) / sizeof(qs[0]); ++i)
    ok &= check_q(qs[i], 100000);
  return ok ? 0 : 1;
}
