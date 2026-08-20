#include "poly_mac_rvv.h"
#include <riscv_vector.h>

/* Barrett core — identical to barrett_rvv.c, static to this TU */
static vuint64m1_t barrett_mul_vl(
        vuint64m1_t va, vuint64m1_t vb,
        vuint64m1_t vmu, vuint64m1_t vq,
        int n_shift, int n7, int n64, int n764,
        size_t vl)
{
    vuint64m1_t hi_ab = __riscv_vmulhu_vv_u64m1(va, vb, vl);
    vuint64m1_t lo_ab = __riscv_vmul_vv_u64m1(va, vb, vl);

    vuint64m1_t x1 = __riscv_vor_vv_u64m1(
                         __riscv_vsrl_vx_u64m1(lo_ab, n_shift, vl),
                         __riscv_vsll_vx_u64m1(hi_ab, n64, vl), vl);

    vuint64m1_t hi2 = __riscv_vmulhu_vv_u64m1(x1, vmu, vl);
    vuint64m1_t lo2 = __riscv_vmul_vv_u64m1(x1, vmu, vl);

    vuint64m1_t q_est;
    if (n7 < 64) {
        q_est = __riscv_vor_vv_u64m1(
                    __riscv_vsrl_vx_u64m1(lo2, n7, vl),
                    __riscv_vsll_vx_u64m1(hi2, n764, vl), vl);
    } else {
        /* (hi2:lo2) >> n7 when n7 >= 64.  CKKS 60-bit moduli use
         * n7=65, so the low 64-bit result is simply hi2 >> 1. */
        q_est = __riscv_vsrl_vx_u64m1(hi2, n7 - 64, vl);
    }

    vuint64m1_t q_rnd = __riscv_vmul_vv_u64m1(q_est, vq, vl);
    vuint64m1_t res   = __riscv_vsub_vv_u64m1(lo_ab, q_rnd, vl);

    vbool64_t m = __riscv_vmsgeu_vv_u64m1_b64(res, vq, vl);
    res = __riscv_vsub_vv_u64m1_mu(m, res, res, vq, vl);
    m   = __riscv_vmsgeu_vv_u64m1_b64(res, vq, vl);
    res = __riscv_vsub_vv_u64m1_mu(m, res, res, vq, vl);

    return res;
}

static void modadd_rvv(uint64_t *acc, const uint64_t *prod,
                       size_t n, uint64_t q)
{
    for (size_t off = 0; off < n; ) {
        size_t vl = __riscv_vsetvl_e64m1(n - off);
        vuint64m1_t vq = __riscv_vmv_v_x_u64m1(q, vl);
        vuint64m1_t vacc = __riscv_vle64_v_u64m1(acc + off, vl);
        vuint64m1_t vprod = __riscv_vle64_v_u64m1(prod + off, vl);
        vuint64m1_t sum = __riscv_vadd_vv_u64m1(vacc, vprod, vl);
        vbool64_t mask = __riscv_vmsgeu_vv_u64m1_b64(sum, vq, vl);
        sum = __riscv_vsub_vv_u64m1_mu(mask, sum, sum, vq, vl);
        __riscv_vse64_v_u64m1(acc + off, sum, vl);
        off += vl;
    }
}

void poly_mac_modmul_rvv(
        uint64_t *out, const uint64_t *a, const uint64_t *b, size_t n,
        uint64_t q, uint64_t mu,
        int n_shift, int n7, int n64, int n764)
{
    for (size_t off = 0; off < n; ) {
        size_t vl = __riscv_vsetvl_e64m1(n - off);
        vuint64m1_t vmu = __riscv_vmv_v_x_u64m1(mu, vl);
        vuint64m1_t vq = __riscv_vmv_v_x_u64m1(q, vl);
        vuint64m1_t va = __riscv_vle64_v_u64m1(a + off, vl);
        vuint64m1_t vb = __riscv_vle64_v_u64m1(b + off, vl);
        vuint64m1_t prod = barrett_mul_vl(va, vb, vmu, vq,
                                          n_shift, n7, n64, n764, vl);
        __riscv_vse64_v_u64m1(out + off, prod, vl);
        off += vl;
    }
}

void poly_mac_modadd_rvv(uint64_t *acc, const uint64_t *prod,
                         size_t n, uint64_t q)
{
    modadd_rvv(acc, prod, n, q);
}

/* Keep acc and the reused b chunk in vector registers across diagonals.
 * diag is a row-major [diags][n] array.  Arithmetic order for every
 * coefficient remains d=0..diags-1, matching repeated poly_mac_rvv calls. */
void poly_mac_diags_held_rvv(
        uint64_t *acc, const uint64_t *diag, const uint64_t *b,
        size_t n, size_t diags,
        uint64_t q, uint64_t mu,
        int n_shift, int n7, int n64, int n764)
{
    for (size_t off = 0; off < n; ) {
        size_t vl = __riscv_vsetvl_e64m1(n - off);
        vuint64m1_t vmu = __riscv_vmv_v_x_u64m1(mu, vl);
        vuint64m1_t vq = __riscv_vmv_v_x_u64m1(q, vl);
        vuint64m1_t vacc = __riscv_vle64_v_u64m1(acc + off, vl);
        vuint64m1_t vb = __riscv_vle64_v_u64m1(b + off, vl);

        for (size_t d = 0; d < diags; ++d) {
            vuint64m1_t va = __riscv_vle64_v_u64m1(diag + d * n + off, vl);
            vuint64m1_t prod = barrett_mul_vl(va, vb, vmu, vq,
                                              n_shift, n7, n64, n764, vl);
            vuint64m1_t sum = __riscv_vadd_vv_u64m1(vacc, prod, vl);
            vbool64_t mask = __riscv_vmsgeu_vv_u64m1_b64(sum, vq, vl);
            vacc = __riscv_vsub_vv_u64m1_mu(mask, sum, sum, vq, vl);
        }

        __riscv_vse64_v_u64m1(acc + off, vacc, vl);
        off += vl;
    }
}

/*
 * poly_mac_rvv — fused Barrett multiply + modular add
 *
 * For each i: prod = a[i]*b[i] mod q  (Barrett)
 *             acc[i] = (acc[i] + prod) mod q  (single conditional subtract,
 *             safe because both operands are in [0,q))
 */
void poly_mac_rvv(
        uint64_t       *acc,
        const uint64_t *a,
        const uint64_t *b,
        size_t          n,
        uint64_t q, uint64_t mu,
        int n_shift, int n7, int n64, int n764)
{
    for (size_t off = 0; off < n; ) {
        size_t vl = __riscv_vsetvl_e64m1(n - off);

        vuint64m1_t vmu  = __riscv_vmv_v_x_u64m1(mu, vl);
        vuint64m1_t vq   = __riscv_vmv_v_x_u64m1(q,  vl);
        vuint64m1_t vacc = __riscv_vle64_v_u64m1(acc + off, vl);
        vuint64m1_t va   = __riscv_vle64_v_u64m1(a   + off, vl);
        vuint64m1_t vb   = __riscv_vle64_v_u64m1(b   + off, vl);

        vuint64m1_t prod = barrett_mul_vl(va, vb, vmu, vq,
                                          n_shift, n7, n64, n764, vl);

        vuint64m1_t sum = __riscv_vadd_vv_u64m1(vacc, prod, vl);
        vbool64_t mask = __riscv_vmsgeu_vv_u64m1_b64(sum, vq, vl);
        sum = __riscv_vsub_vv_u64m1_mu(mask, sum, sum, vq, vl);
        __riscv_vse64_v_u64m1(acc + off, sum, vl);
        off += vl;
    }
}
