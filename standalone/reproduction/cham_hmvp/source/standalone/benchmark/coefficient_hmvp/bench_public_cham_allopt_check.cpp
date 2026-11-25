#include "public_cham.h"
#include <iostream>
using namespace coefficient_hmvp;
int main(int argc,char **argv) {
    if(argc!=2)return 2;
    try {
        auto f=ReadPublicChamFixture(argv[1]);auto p=PreparePublicCham(f,true,true,7);
        publicChamAllOptVerifyNodes=true;
        uint64_t seed=0x7b9129;
        // Independent dense inputs, all Galois indices, and zero/q-1 boundaries.
        for(unsigned sample=0;sample<3;++sample)for(const auto &key:p.nttKeys) {
            auto a=f.reference;
            for(unsigned c=0;c<2;++c)for(unsigned t=0;t<2;++t)for(unsigned i=0;i<a.ringDimension;++i) {
                seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;
                a.At(c,t,i)=sample==0?seed%a.moduli[t]:sample==1?(i%2?a.moduli[t]-1:0):0;
            }
            EvalPublicChamGalois(a,key,f.parameters,p.nttPlans,nullptr,true);
        }
        std::cout<<"ALLOPT_ALL_KEY_ORACLE=PASS\nALLOPT_ORACLE_CALLS="<<publicChamAllOptVerifiedNodes<<"\n";
    }catch(const std::exception &e){std::cerr<<e.what()<<"\n";return 1;}
}
