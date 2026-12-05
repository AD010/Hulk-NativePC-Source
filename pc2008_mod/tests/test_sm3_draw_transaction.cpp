#include "Sm3DrawTransaction.h"
#include <array>
#include <cassert>
#include <iostream>
using namespace hulkpc::sm3;
int main(){
    unsigned cases=0;
    // Every phase: success, explicit failure, exception. Verify phase order,
    // callback count, status precedence, and the permitted fallback decision.
    for(unsigned p=0;p<3;++p)for(unsigned d=0;d<3;++d)
    for(unsigned b=0;b<3;++b)for(unsigned s=0;s<3;++s){
        std::array<unsigned,4> order{};unsigned n=0;
        auto phase=[&](unsigned id,unsigned mode)->int{
            assert(n<order.size());order[n++]=id;
            if(mode==2)throw id;
            return mode==1?-int(id):0;
        };
        bool attempted=true,restored=true;
        int hr=RunDrawTransaction(-99,[](int x)noexcept{return x<0;},
            [&]{return phase(1,p);},[&]{return phase(2,d);},
            [&]{return phase(3,b);},[&]{return phase(4,s);},attempted,restored);
        auto status=[](unsigned id,unsigned mode){return mode==2?-99:mode==1?-int(id):0;};
        const bool drew=p==0;
        const int expected=s?status(4,s):b?status(3,b):p?status(1,p):status(2,d);
        assert(hr==expected&&attempted==drew&&restored==(b==0&&s==0));
        assert(n==(drew?4u:3u)&&order[0]==1&&order[n-2]==3&&order[n-1]==4);
        if(drew)assert(order[1]==2);
        const bool fallback=!attempted&&restored;
        assert(fallback==(p!=0&&b==0&&s==0));
        ++cases;
    }
    std::cout<<cases<<" draw transaction combinations passed\n";
}
