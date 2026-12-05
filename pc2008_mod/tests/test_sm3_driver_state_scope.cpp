#include "Sm3DriverStateScope.h"
#include <cassert>
#include <array>
#include <iostream>
#include <thread>
#include <stdexcept>
using hulkpc::sm3::DriverStateScope;

struct Device {
    int shader=1,texture=2,sampler=3,engineSampler=3;
    unsigned enhancements=0,draws=0;
    std::array<int,3> snapshot{};
    void SetShader(int v){
        if(!DriverStateScope::Active(this)){++enhancements;v+=100;}
        shader=v;
    }
    void SetTexture(int v){
        texture=v;
        if(!DriverStateScope::Active(this)){++enhancements;sampler=engineSampler+100;}
    }
    void SetSampler(int v){
        if(!DriverStateScope::Active(this)){++enhancements;engineSampler=v;v+=100;}
        sampler=v;
    }
    void Capture(){
        if(!DriverStateScope::Active(this)){++enhancements;sampler=engineSampler;}
        snapshot={shader,texture,sampler};
    }
    void Apply(){
        shader=snapshot[0];texture=snapshot[1];sampler=snapshot[2];
        if(!DriverStateScope::Active(this)){++enhancements;engineSampler=sampler;sampler+=100;}
    }
    void Draw(){
        if(!DriverStateScope::Active(this))++enhancements;
        ++draws;
    }
};
int main(){
    Device a,b;
    assert(!DriverStateScope::Active(&a)&&!DriverStateScope::Active(nullptr));
    a.SetSampler(7);assert(a.sampler==107&&a.engineSampler==7);
    for(unsigned i=0;i<10000;++i){
        const auto count=a.enhancements,other=b.enhancements;
        const std::array<int,3> prior{a.shader,a.texture,a.sampler};
        {
            DriverStateScope outer(&a);
            assert(DriverStateScope::Active(&a)&&!DriverStateScope::Active(&b));
            a.Capture();
            {
                DriverStateScope inner(&a);
                a.SetShader(20);a.SetTexture(21);a.SetSampler(22);
                assert(a.shader==20&&a.texture==21&&a.sampler==22&&a.engineSampler==7);
            }
            {
                DriverStateScope nested(&b);
                assert(DriverStateScope::Active(&a)&&DriverStateScope::Active(&b));
                b.SetSampler(12);assert(b.sampler==12);
            }
            assert(!DriverStateScope::Active(&b));
            if(i%2==0)a.Draw();
            a.Apply();
            assert(a.shader==prior[0]&&a.texture==prior[1]&&a.sampler==prior[2]);
            try{DriverStateScope throwing(&b);throw std::runtime_error("test");}catch(const std::runtime_error&){}
            assert(!DriverStateScope::Active(&b)&&DriverStateScope::Active(&a));
        }
        assert(!DriverStateScope::Active(&a)&&a.enhancements==count&&b.enhancements==other&&a.engineSampler==7);
    }
    {
        DriverStateScope owner(&a);
        std::thread independent([&]{assert(!DriverStateScope::Active(&a));DriverStateScope local(&b);assert(DriverStateScope::Active(&b));});
        independent.join();
        assert(DriverStateScope::Active(&a)&&!DriverStateScope::Active(&b));
    }
    a.SetSampler(8);assert(a.engineSampler==8&&a.sampler==108&&a.draws==5000);
    std::cout<<"10000 isolated driver transactions; nested, exception and thread isolation passed\n";
}
