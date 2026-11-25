#include "public_cham.h"
#include "public_cham_allopt.h"
#include <algorithm>
#include <stdexcept>
#include <memory>
namespace coefficient_hmvp {
bool publicChamAllOptVerifyNodes=false;
uint64_t publicChamAllOptVerifiedNodes=0;
static uint64_t shoup(uint64_t x,uint64_t q) {return (static_cast<__uint128_t>(x)<<64)/q;}
static public_cham_allopt_plan view(const PublicChamNttPlan &p) {
    public_cham_allopt_plan v{};v.n=p.ringDimension;v.q=p.modulus;v.inverse_n=p.inverseN;
    v.inverse_n_precon=p.alloptInverseNPrecon;v.inverse_p_precon=p.alloptInversePPrecon;
    v.reciprocal=p.alloptReciprocal;v.pairs=p.alloptForward.size();
    for(unsigned i=0;i<v.pairs;++i) {
        v.forward[i]=p.alloptForward[i].data();v.inverse[i]=p.alloptInverse[i].data();
        v.forward_width[i]=p.alloptForward[i].size()/6;v.inverse_width[i]=p.alloptInverse[i].size()/6;
    }
    return v;
}
void PreparePublicChamAllOpt(PublicChamPrepared &p) {
    const unsigned n=p.fixture.parameters.ringDimension;
    if(n!=256 && n!=4096)throw std::invalid_argument("allopt N256/N4096 only");
    for(auto &plan:p.nttPlans) {
        const uint64_t q=plan.modulus;
        plan.alloptInverseNPrecon=shoup(plan.inverseN,q);plan.alloptInversePPrecon=shoup(plan.inverseP,q);
        plan.alloptReciprocal=(static_cast<__uint128_t>(1)<<64)/q;
        auto inverse=plan.h4Inverse;
        for(unsigned i=n/2;i<n;++i)inverse[i]=(static_cast<__uint128_t>(inverse[i])*plan.inverseN)%q;
        for(unsigned m=1;m<n;m*=4) {
            unsigned width=std::max(8u,m);std::vector<uint64_t> table(6*width);
            for(unsigned i=0;i<width;++i) {
                unsigned index[3]={m+i%m,2*m+(2*i)%(2*m),2*m+(2*i+1)%(2*m)};
                for(unsigned j=0;j<3;++j) {
                    auto x=plan.h4Forward[index[j]];table[(2*j)*width+i]=x;table[(2*j+1)*width+i]=shoup(x,q);
                }
            }
            plan.alloptForward.push_back(std::move(table));
        }
        for(unsigned m=n/2;m>=2;m/=4) {
            unsigned width=std::max(8u,m/2);std::vector<uint64_t> table(6*width);
            for(unsigned i=0;i<width;++i) {
                unsigned index[3]={m+(2*i)%m,m+(2*i+1)%m,m/2+i%(m/2)};
                for(unsigned j=0;j<3;++j) {
                    auto x=inverse[index[j]];table[(2*j)*width+i]=x;table[(2*j+1)*width+i]=shoup(x,q);
                }
            }
            plan.alloptInverse.push_back(std::move(table));
        }
    }
    for(auto &key:p.nttKeys) {
        key.alloptTerms=key.terms;key.alloptPrecon=key.terms;
        for(unsigned j=0;j<2;++j)for(unsigned c=0;c<2;++c)for(unsigned t=0;t<3;++t)
            for(unsigned i=0;i<n;++i) {
                unsigned reverse=0;for(unsigned x=i,b=n;b>1;b>>=1,x>>=1)reverse=(reverse<<1)|(x&1);
                unsigned local=i%16,position=i-local+(local&1)*8+(local>>1);
                auto x=key.terms[j].At(c,t,reverse);
                key.alloptTerms[j].At(c,t,position)=x;
                key.alloptPrecon[j].At(c,t,position)=shoup(x,key.terms[j].moduli[t]);
            }
    }
}
RawRnsCiphertext EvalPublicChamAllOpt(const RawRnsCiphertext &rotated,const PublicChamKey &key,
    const QpToQParameters &p,const std::vector<PublicChamNttPlan> &plans,PublicChamStats *stats) {
    unsigned n=p.ringDimension;
    if(key.alloptTerms.size()!=2 || key.alloptPrecon.size()!=2)throw std::invalid_argument("allopt key not prepared");
    auto qp=p.retainedModuli;qp.push_back(p.specialModulus);
    // Scratch lifetime is one Galois call; first-term stores overwrite all accumulators.
    std::unique_ptr<uint64_t[]> accum(new uint64_t[6*n]),digit(new uint64_t[n]),scratch(new uint64_t[n]);
    uint64_t workBefore[3],workAfter[3];public_cham_allopt_work(workBefore);
    auto out=AllocateRawRnsCiphertext(n,2,p.retainedModuli);
    public_cham_allopt_plan v[3]={view(plans[0]),view(plans[1]),view(plans[2])};
    for(unsigned t=0;t<3;++t)for(unsigned j=0;j<2;++j) {
        public_cham_allopt_digit(&rotated.At(1,j,0),digit.get(),n,qp[j],qp[t]);
        public_cham_allopt_forward(&v[t],digit.get(),scratch.get(),accum.get()+t*n,accum.get()+(3+t)*n,
            &key.alloptTerms[j].At(0,t,0),&key.alloptTerms[j].At(1,t,0),
            &key.alloptPrecon[j].At(0,t,0),&key.alloptPrecon[j].At(1,t,0),j==0);
    }
    for(unsigned c=0;c<2;++c) {
        auto special=accum.get()+(c*3+2)*n;
        public_cham_allopt_inverse(&v[2],special,scratch.get(),0,0,nullptr,special,nullptr);
        for(unsigned t=0;t<2;++t)
            public_cham_allopt_inverse(&v[t],accum.get()+(c*3+t)*n,scratch.get(),p.specialModulus,
                plans[t].inverseP,special,&out.At(c,t,0),c==0?&rotated.At(0,t,0):nullptr);
    }
    public_cham_allopt_work(workAfter);
    if(workAfter[0]-workBefore[0]!=12*n || workAfter[1]-workBefore[1]!=4*n || workAfter[2]-workBefore[2]!=2*n)
        throw std::runtime_error("allopt actual consumer coverage mismatch");
    if(stats) {
        ++stats->keySwitches;++stats->keyModDown;stats->decompositionForward+=6;stats->keyProducts+=12;
        stats->fusedPointwiseProducts+=12;stats->keyInverse+=6;
        ++stats->alloptKeySwitches;stats->alloptForward+=6;stats->alloptInverse+=6;
        stats->alloptM1Coefficients+=12*n;stats->alloptA2Coefficients+=4*n;
    }
    return out;
}
}
