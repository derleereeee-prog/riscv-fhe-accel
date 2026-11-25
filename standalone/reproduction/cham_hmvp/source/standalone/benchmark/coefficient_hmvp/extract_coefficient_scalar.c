#include "extract_coefficient_scalar.h"

static uint64_t g_extraction_calls = 0;
static uint64_t g_lift_calls = 0;

static uint64_t negate_mod(uint64_t value, uint64_t modulus) {
    return value == 0 ? 0 : modulus - value;
}

void extract_coefficient_scalar(const uint64_t* source, uint64_t* destination,
                                uint32_t N, uint32_t index, uint64_t modulus) {
    ++g_extraction_calls;
    for (uint32_t i = 0; i <= index; ++i)
        destination[i] = negate_mod(source[index - i], modulus);
    for (uint32_t i = index + 1; i < N; ++i)
        destination[i] = source[N + index - i];
}

void lift_extracted_lwe_scalar(const uint64_t* source, uint64_t* destination,
                               uint32_t N, uint64_t modulus) {
    ++g_lift_calls;
    destination[0] = negate_mod(source[0], modulus);
    for (uint32_t i = 1; i < N; ++i)
        destination[N - i] = source[i];
}

uint64_t coefficient_hmvp_scalar_extraction_calls(void) {
    return g_extraction_calls;
}

uint64_t coefficient_hmvp_scalar_lift_calls(void) {
    return g_lift_calls;
}
