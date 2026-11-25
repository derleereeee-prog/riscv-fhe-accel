// Paired KL/Pease stages ported from the validated Ara N256 recipe.
// Generalized stage/table offsets admit N256 and N4096, VL8, single caller.
#include "public_cham_allopt.h"
#include <stdlib.h>
#include <riscv_vector.h>
#include "../../../external_repos/ara/apps/fhe_cham_packing/ntt_m1_boundary.h"
#include "../../../external_repos/ara/apps/fhe_cham_packing/inverse_a2_group2.h"
cham_ntt_m1_context cham_ntt_m1;
cham_inverse_a2_group2_context cham_inverse_a2_group2;
void public_cham_allopt_work(uint64_t *out) {
    out[0]=cham_ntt_m1.coefficient_work;out[1]=cham_inverse_a2_group2.work;
    out[2]=cham_inverse_a2_group2.c0_work;
}
static inline vuint64m1_t product(vuint64m1_t x,vuint64m1_t w,vuint64m1_t pre,uint64_t q) {
    vuint64m1_t est=__riscv_vmulhu_vv_u64m1(x,pre,8);
    return __riscv_vnmsac_vx_u64m1(__riscv_vmul_vv_u64m1(x,w,8),q,est,8);
}
static inline vuint64m1_t reduce(vuint64m1_t x,uint64_t q) {
    return __riscv_vminu_vv_u64m1(x,__riscv_vsub_vx_u64m1(x,q,8),8);
}
static inline vuint64m1_t plus(vuint64m1_t a,vuint64m1_t b,uint64_t q) {
    return reduce(__riscv_vadd_vv_u64m1(a,b,8),q);
}
static inline vuint64m1_t difference(vuint64m1_t a,vuint64m1_t b,uint64_t q) {
    return __riscv_vadd_vx_u64m1(__riscv_vsub_vv_u64m1(a,b,8),q,8);
}
static void admit(const public_cham_allopt_plan *p) {
    if ((p->n!=256 && p->n!=4096) || __riscv_vsetvl_e64m1(p->n)!=8 || p->q>=(1ULL<<61)) abort();
}
void public_cham_allopt_digit(const uint64_t *src,uint64_t *dst,uint32_t n,uint64_t sq,uint64_t q) {
    if(sq>q && sq-q>q) abort();
    for(uint32_t i=0;i<n;i+=8) {
        vuint64m1_t x=__riscv_vle64_v_u64m1(src+i,8);
        if(sq>q)x=reduce(x,q);
        __riscv_vse64_v_u64m1(dst+i,x,8);
    }
}
void public_cham_allopt_forward(const public_cham_allopt_plan *p,uint64_t *data,uint64_t *aux,
    uint64_t *acc0,uint64_t *acc1,const uint64_t *k0,const uint64_t *k1,
    const uint64_t *kp0,const uint64_t *kp1,unsigned first) {
    admit(p);
    cham_ntt_m1.q=p->q;cham_ntt_m1.mode=3;cham_ntt_m1.first_term=first;
    cham_ntt_m1.acc[0]=acc0;cham_ntt_m1.acc[1]=acc1;
    cham_ntt_m1.key[0]=k0;cham_ntt_m1.key[1]=k1;
    cham_ntt_m1.key_precon[0]=kp0;cham_ntt_m1.key_precon[1]=kp1;
    uint64_t *input=data,*output=aux;uint32_t quarter=p->n/4;
    static const uint64_t zip[16]={0,8,1,9,2,10,3,11,4,12,5,13,6,14,7,15};
    for(uint32_t stage=0;stage<p->pairs;++stage) {
        unsigned width=p->forward_width[stage];const uint64_t *table=p->forward[stage];
        for(uint32_t b=0;b<quarter;b+=8) {
            unsigned off=b%width;
            vuint64m1_t wa=__riscv_vle64_v_u64m1(table+off,8),pa=__riscv_vle64_v_u64m1(table+width+off,8);
            vuint64m1_t wb=__riscv_vle64_v_u64m1(table+2*width+off,8),pb=__riscv_vle64_v_u64m1(table+3*width+off,8);
            vuint64m1_t wc=__riscv_vle64_v_u64m1(table+4*width+off,8),pc=__riscv_vle64_v_u64m1(table+5*width+off,8);
            vuint64m1_t u0=__riscv_vle64_v_u64m1(input+b,8),u1=__riscv_vle64_v_u64m1(input+b+quarter,8);
            vuint64m1_t v0=product(__riscv_vle64_v_u64m1(input+b+2*quarter,8),wa,pa,p->q);
            vuint64m1_t v1=product(__riscv_vle64_v_u64m1(input+b+3*quarter,8),wa,pa,p->q);
            vuint64m1_t s0=plus(u0,v0,2*p->q),d0=reduce(difference(u0,v0,2*p->q),2*p->q);
            vuint64m1_t s1=product(plus(u1,v1,2*p->q),wb,pb,p->q);
            vuint64m1_t d1=product(reduce(difference(u1,v1,2*p->q),2*p->q),wc,pc,p->q);
            vuint64m1_t r0=plus(s0,s1,2*p->q),r1=reduce(difference(s0,s1,2*p->q),2*p->q);
            vuint64m1_t r2=plus(d0,d1,2*p->q),r3=reduce(difference(d0,d1,2*p->q),2*p->q);
            if(stage+1==p->pairs) {
                vuint64m2_t ev=__riscv_vset_v_u64m1_u64m2(__riscv_vlmul_ext_v_u64m1_u64m2(r0),1,r2);
                vuint64m2_t od=__riscv_vset_v_u64m1_u64m2(__riscv_vlmul_ext_v_u64m1_u64m2(r1),1,r3);
                vuint64m2_t zi=__riscv_vle64_v_u64m2(zip,16);
                ev=__riscv_vrgather_vv_u64m2(ev,zi,16);od=__riscv_vrgather_vv_u64m2(od,zi,16);
                cham_ntt_m1_resident(4*b,__riscv_vget_v_u64m2_u64m1(ev,0),__riscv_vget_v_u64m2_u64m1(od,0),8);
                cham_ntt_m1_resident(4*b+16,__riscv_vget_v_u64m2_u64m1(ev,1),__riscv_vget_v_u64m2_u64m1(od,1),8);
            } else {
                __riscv_vsse64_v_u64m1(output+4*b,32,r0,8);__riscv_vsse64_v_u64m1(output+4*b+1,32,r1,8);
                __riscv_vsse64_v_u64m1(output+4*b+2,32,r2,8);__riscv_vsse64_v_u64m1(output+4*b+3,32,r3,8);
            }
        }
        uint64_t *swap=input;input=output;output=swap;
    }
    cham_ntt_m1.mode=0;
}
void public_cham_allopt_inverse(const public_cham_allopt_plan *p,uint64_t *data,uint64_t *aux,
    uint64_t special_q,uint64_t inverse_p,const uint64_t *special,uint64_t *destination,const uint64_t *c0) {
    admit(p);uint32_t quarter=p->n/4;uint64_t *input=data,*output=aux;
    cham_inverse_a2_group2_context consumer={0};
    if(special) {
        consumer.q=p->q;consumer.p=special_q;consumer.inverse=inverse_p;
        consumer.precon=p->inverse_p_precon;
        consumer.reciprocal=p->reciprocal;
        consumer.special=special;consumer.output=destination;consumer.c0=c0;consumer.mode=2;
    }
    static const uint64_t packed_offsets[8]={0,16,32,48,128,144,160,176};
    vuint64m1_t packed=__riscv_vle64_v_u64m1(packed_offsets,8);
    for(uint32_t stage=0;stage<p->pairs;++stage) {
        unsigned width=p->inverse_width[stage];const uint64_t *table=p->inverse[stage];
        int final=stage+1==p->pairs;
        for(uint32_t b=0;b<quarter;b+=8) {
            unsigned off=b%width;
            vuint64m1_t wa=__riscv_vle64_v_u64m1(table+off,8),pa=__riscv_vle64_v_u64m1(table+width+off,8);
            vuint64m1_t wb=__riscv_vle64_v_u64m1(table+2*width+off,8),pb=__riscv_vle64_v_u64m1(table+3*width+off,8);
            vuint64m1_t wc=__riscv_vle64_v_u64m1(table+4*width+off,8),pc=__riscv_vle64_v_u64m1(table+5*width+off,8);
            vuint64m1_t u0,v0,u1,v1;
            if(!stage) {
                u0=__riscv_vluxei64_v_u64m1(input+4*b,packed,8);v0=__riscv_vluxei64_v_u64m1(input+4*b+8,packed,8);
                u1=__riscv_vluxei64_v_u64m1(input+4*b+1,packed,8);v1=__riscv_vluxei64_v_u64m1(input+4*b+9,packed,8);
            } else {
                u0=__riscv_vlse64_v_u64m1(input+4*b,32,8);v0=__riscv_vlse64_v_u64m1(input+4*b+1,32,8);
                u1=__riscv_vlse64_v_u64m1(input+4*b+2,32,8);v1=__riscv_vlse64_v_u64m1(input+4*b+3,32,8);
            }
            vuint64m1_t s0=__riscv_vadd_vv_u64m1(u0,v0,8),s1=__riscv_vadd_vv_u64m1(u1,v1,8);
            if(!stage) {
                vuint64m1_t inv=__riscv_vmv_v_x_u64m1(p->inverse_n,8),pre=__riscv_vmv_v_x_u64m1(p->inverse_n_precon,8);
                s0=product(s0,inv,pre,p->q);s1=product(s1,inv,pre,p->q);
            } else {s0=reduce(s0,2*p->q);s1=reduce(s1,2*p->q);}
            vuint64m1_t d0=product(difference(u0,v0,2*p->q),wa,pa,p->q),d1=product(difference(u1,v1,2*p->q),wb,pb,p->q);
            vuint64m1_t r0=__riscv_vadd_vv_u64m1(s0,s1,8),r1=__riscv_vadd_vv_u64m1(d0,d1,8);
            if(!(final && special)) {r0=reduce(r0,2*p->q);r1=reduce(r1,2*p->q);}
            vuint64m1_t r2=product(difference(s0,s1,2*p->q),wc,pc,p->q),r3=product(difference(d0,d1,2*p->q),wc,pc,p->q);
            if(final && special) {
                cham_inverse_a2_group2_consume(b,b+quarter,r0,r1,8,&consumer);
                cham_inverse_a2_group2_consume(b+2*quarter,b+3*quarter,r2,r3,8,&consumer);
            } else {
                if(final){r0=reduce(r0,p->q);r1=reduce(r1,p->q);r2=reduce(r2,p->q);r3=reduce(r3,p->q);}
                uint64_t *dst=final?destination:output;
                __riscv_vse64_v_u64m1(dst+b,r0,8);__riscv_vse64_v_u64m1(dst+b+quarter,r1,8);
                __riscv_vse64_v_u64m1(dst+b+2*quarter,r2,8);__riscv_vse64_v_u64m1(dst+b+3*quarter,r3,8);
            }
        }
        uint64_t *swap=input;input=output;output=swap;
    }
}
