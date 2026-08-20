#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>

static uint64_t reference(uint64_t s, uint64_t w, uint64_t q) {
  return s >= w ? s - w : s + q - w;
}

static uint64_t a1(uint64_t s, uint64_t w, uint64_t q) {
  uint64_t d0 = s - w;
  uint64_t tmp = d0 + q;
  return d0 < tmp ? d0 : tmp;
}

static uint64_t mix64(uint64_t x) {
  x ^= x >> 30;
  x *= UINT64_C(0xbf58476d1ce4e5b9);
  x ^= x >> 27;
  x *= UINT64_C(0x94d049bb133111eb);
  return x ^ (x >> 31);
}

static int check(uint64_t s, uint64_t w, uint64_t q, const char *name) {
  uint64_t got = a1(s, w, q);
  uint64_t want = reference(s, w, q);
  if (got == want)
    return 0;
  fprintf(stderr, "%s: s=%" PRIu64 " w=%" PRIu64 " got=%" PRIu64
                  " want=%" PRIu64 "\n", name, s, w, got, want);
  return 1;
}

int main(void) {
  const uint64_t q = UINT64_C(1125899906842597);
  const uint64_t edge[][2] = {
      {0, 0}, {q - 1, 0}, {0, q - 1}, {1, 0}, {0, 1},
      {q / 2, q / 2}, {q / 2 + 1, q / 2}, {q / 2, q / 2 + 1},
  };
  for (unsigned i = 0; i < sizeof(edge) / sizeof(edge[0]); ++i)
    if (check(edge[i][0], edge[i][1], q, "edge")) return 1;
  for (uint64_t i = 0; i < UINT64_C(1000000); ++i) {
    uint64_t s = mix64(2 * i) % q;
    uint64_t w = mix64(2 * i + 1) % q;
    if (check(s, w, q, "random")) return 1;
  }
  puts("A1_BORROW_EDGE_TEST_PASS edges=8 random=1000000");
  return 0;
}
