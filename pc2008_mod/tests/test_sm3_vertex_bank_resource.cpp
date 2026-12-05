#include "Sm3PassBinding.h"
#include <cassert>
#include <iostream>
using namespace hulkpc::sm3;
int main(){
    for(unsigned i=0;i<1000;++i){
        IDirect3DDevice9 dev,foreignDevice;
        IDirect3DVertexShader9 vs;IDirect3DPixelShader9 ps;
        IDirect3DTexture9 old,foreign;
        old.owner=&dev;foreign.owner=&foreignDevice;dev.bound=&old;
        const auto states=dev.samplers;
        std::array<BindingOp,1> ops{{{BindingKind::VertexBankTexture,1,3,1,0}}};
        PassInputs inputs;inputs.vsValid.set();inputs.vs[i%256]={1,2,3,4};
        bool attempted=false,restored=false;unsigned draws=0;
        auto draw=[&](){++draws;assert(DriverStateScope::Active(&dev));assert(dev.bound==&dev.scratch&&dev.scratch.refs==1);assert(!std::memcmp(dev.scratch.bytes.data(),inputs.vs.data(),4096));return S_OK;};
        inputs.vsValid.reset(i%256);
        assert(FAILED(ExecuteBoundPass(&dev,&vs,&ps,ops,inputs,draw,attempted,restored))&&!attempted&&restored&&dev.creates==0&&dev.stateCreates==0);
        inputs.vsValid.set();inputs.vertexBankTexture=&foreign;
        assert(FAILED(ExecuteBoundPass(&dev,&vs,&ps,ops,inputs,draw,attempted,restored))&&!attempted&&restored&&foreign.locks==0&&dev.stateCreates==0);
        inputs.vertexBankTexture=nullptr;
        assert(SUCCEEDED(ExecuteBoundPass(&dev,&vs,&ps,ops,inputs,draw,attempted,restored))&&attempted&&restored&&draws==1&&dev.creates==1&&dev.scratch.refs==0&&dev.state.refs==0&&dev.bound==&old&&dev.samplers==states);
        dev.calls=0;dev.fail1=2;dev.fail2=3;
        assert(FAILED(ExecuteBoundPass(&dev,&vs,&ps,ops,inputs,draw,attempted,restored))&&!attempted&&!restored&&draws==1&&dev.stateApplies==2&&dev.scratch.refs==0&&dev.state.refs==0);
        assert(dev.bound==&old&&dev.samplers==states&&old.refs==1&&!DriverStateScope::Active(&dev));
    }
    std::cout<<"1000 full executor private-bank fixture sets passed\n";
}
