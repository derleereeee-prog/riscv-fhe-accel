// Functional boundary checks for the frozen paired-Shoup/A2 implementation.
// Compile with the recorded allopt_rvv definitions and -I<frozen source dir>.
#include <stdio.h>
#include <public_cham_allopt_rvv.c>

#if !defined(CHAM_INVERSE_A2_LAZY_CENTER) || !defined(CHAM_M1_LAZY_ACC)
#error "Use the final backend's recorded lazy-center/lazy-accumulate definitions"
#endif

static uint64_t mod_product(uint64_t a, uint64_t b, uint64_t q) {
    return (uint64_t)((__uint128_t)a * b % q);
}

static uint64_t mod_power(uint64_t a, uint64_t e, uint64_t q) {
    uint64_t out = 1;
    for (; e; e >>= 1, a = mod_product(a, a, q))
        if (e & 1) out = mod_product(out, a, q);
    return out;
}

static int equal_words(const uint64_t *a, uint64_t expected, unsigned count,
                       const char *operation, uint64_t q) {
    for (unsigned i = 0; i < count; ++i)
        if (a[i] != expected) {
            fprintf(stderr, "%s q=%llu lane=%u actual=%llu expected=%llu\n",
                    operation, (unsigned long long)q, i,
                    (unsigned long long)a[i], (unsigned long long)expected);
            return 0;
        }
    return 1;
}

int main(void) {
    const uint64_t primes[] = {17314086913ULL, 17180393473ULL, 274886295553ULL};
    unsigned shoup_cases = 0, butterfly_cases = 0, a2_cases = 0, digit_cases = 0;
    if (__riscv_vsetvl_e64m1(16) != 8 || __riscv_vsetvl_e64m2(16) != 16)
        return 2;
    for (unsigned tower = 0; tower < 3; ++tower) {
        const uint64_t q = primes[tower];
        const uint64_t xs[] = {0, 1, q - 1, 2*q - 1, 4*q - 1, 6*q - 1, UINT64_MAX};
        const uint64_t ws[] = {0, 1, q - 1};
        for (unsigned i = 0; i < sizeof(xs)/sizeof(xs[0]); ++i)
            for (unsigned j = 0; j < sizeof(ws)/sizeof(ws[0]); ++j) {
                const uint64_t x = xs[i], w = ws[j];
                const uint64_t pre = (uint64_t)(((__uint128_t)w << 64) / q);
                const uint64_t estimate = (uint64_t)(((__uint128_t)x * pre) >> 64);
                const __uint128_t residual = (__uint128_t)x*w - (__uint128_t)estimate*q;
                uint64_t out[8];
                __riscv_vse64_v_u64m1(out, product(__riscv_vmv_v_x_u64m1(x,8),
                    __riscv_vmv_v_x_u64m1(w,8), __riscv_vmv_v_x_u64m1(pre,8),q),8);
                if (residual >= 2*q || !equal_words(out,(uint64_t)residual,8,"Shoup",q))
                    return 1;
                __riscv_vse64_v_u64m1(out,reduce(__riscv_vle64_v_u64m1(out,8),q),8);
                if (!equal_words(out,mod_product(x,w,q),8,"Shoup canonical",q)) return 1;
                ++shoup_cases;
            }
        const uint64_t uv[] = {0, q - 1, 2*q - 1};
        for (unsigned i = 0; i < 3; ++i) for (unsigned j = 0; j < 3; ++j) {
            vuint64m1_t u = __riscv_vmv_v_x_u64m1(uv[i],8);
            vuint64m1_t v = __riscv_vmv_v_x_u64m1(uv[j],8);
            uint64_t out[8];
            __riscv_vse64_v_u64m1(out,plus(u,v,2*q),8);
            if (!equal_words(out,(uv[i]+uv[j])%(2*q),8,"Butterfly sum",q)) return 1;
            __riscv_vse64_v_u64m1(out,reduce(difference(u,v,2*q),2*q),8);
            if (!equal_words(out,(uv[i]+2*q-uv[j])%(2*q),8,"Butterfly difference",q))
                return 1;
            ++butterfly_cases;
        }
    }
    for (unsigned source = 0; source < 2; ++source)
        for (unsigned target = 0; target < 3; ++target) {
            uint64_t in[256], out[256];
            for (unsigned i = 0; i < 256; ++i) in[i] = i%2 ? primes[source]-1 : 0;
            public_cham_allopt_digit(in,out,256,primes[source],primes[target]);
            for (unsigned i = 0; i < 256; ++i)
                if (out[i] != in[i]%primes[target]) return 1;
            ++digit_cases;
        }
    const uint64_t p = primes[2];
    const uint64_t special_values[] = {0, 1, p/2, p/2+1, p-1};
    for (unsigned tower = 0; tower < 2; ++tower) {
        const uint64_t q = primes[tower], inv = mod_power(p%q,q-2,q);
        const uint64_t retained_values[] = {0, q-1, 2*q-1, 4*q-1};
        for (unsigned i = 0; i < 4; ++i) for (unsigned j = 0; j < 5; ++j)
            for (unsigned with_c0 = 0; with_c0 < 2; ++with_c0) {
                uint64_t special[16], c0[16], out[16];
                for (unsigned k = 0; k < 16; ++k) {
                    special[k] = special_values[j]; c0[k] = q-1; out[k] = UINT64_MAX;
                }
                cham_inverse_a2_group2_context state = {0};
                state.q=q; state.p=p; state.inverse=inv;
                state.precon=(uint64_t)(((__uint128_t)inv<<64)/q);
                state.reciprocal=(uint64_t)(((__uint128_t)1<<64)/q);
                state.special=special; state.output=out; state.c0=with_c0?c0:NULL;
                state.mode=2;
                vuint64m1_t v=__riscv_vmv_v_x_u64m1(retained_values[i],8);
#ifdef CHAM_INVERSE_A2_CONTEXT_SNAPSHOT
                cham_inverse_a2_group2_consume(0,8,v,v,8,&state);
#else
                cham_inverse_a2_group2=state;
                cham_inverse_a2_group2_consume(0,8,v,v,8);
#endif
                uint64_t centered = special_values[j] <= p/2 ? special_values[j]%q :
                    (q-(p-special_values[j])%q)%q;
                uint64_t expected = mod_product((retained_values[i]%q+q-centered)%q,inv,q);
                if (with_c0) expected=(expected+q-1)%q;
                if (!equal_words(out,expected,16,"Fused A2",q)) return 1;
                ++a2_cases;
            }
    }
    printf("SHOUP_RANGE_CASES=%u\nBUTTERFLY_RANGE_CASES=%u\nDIGIT_CASES=%u\nA2_BOUNDARY_CASES=%u\n",
           shoup_cases,butterfly_cases,digit_cases,a2_cases);
    puts("ALLOPT_RANGE_CONTRACTS=PASS");
    return 0;
}
