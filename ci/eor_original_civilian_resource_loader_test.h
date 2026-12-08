#pragma once
#include "eor_original_civilian_resource_loader.h"
#include <cstdlib>
#include <map>

inline void TestOriginalCivilianResourceLoader(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m,refs;U prepared=0,loaded=0,views=0,ready=0,commands=0,selected=0,tracked=0,removed=0,inserted=0,category=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}
    U ReadByte(U a){return ReadWord(a)&255u;}
    U ReadHalf(U a){return ReadWord(a)>>16u;}
    void WriteWord(U a,U v){m[a]=v;}
    void WriteByte(U a,U v){m[a]=v&255u;}
    void PrepareOriginalCivilianObject(U p){Check(p==0x20000u);++prepared;}
    void ReleaseOriginalCivilianResource(U p){Check(refs.at(p)>0u);--refs[p];}
    void RetainOriginalCivilianResource(U p){++refs[p];}
    void RemoveOriginalCivilianParentIndex(U table,U p){Check(table==0x82ed3694u&&p==0x1112u);++removed;}
    U InsertOriginalCivilianParentIndex(U table,U parent,U id,U p,U one){Check(table==0x82ed3694u&&parent==0x81000u&&id==0x4a18b806u&&p==0x20000u&&one==1u);++inserted;return 0x7777u;}
    U LoadOriginalCivilianResource(U g,U id,U a,U b){Check(g==0x82e67a9cu&&!a&&!b&&(id==0x12345678u||id==0x4567u));++loaded;const U p=id==0x12345678u?0x80000u:0x80100u;++refs[p];return p;}
    void BuildOriginalCivilianResourceView(U v,U r){Check(v==0x7000ffb0u&&(r==0x80000u||r==0x80100u));++views;const bool second=r==0x80100u;const U d=second?0x83100u:0x83000u;++refs[d];WriteWord(v,0x40u);WriteWord(v+4u,d);WriteWord(v+8u,0xffffffffu);WriteWord(v+12u,second?0xa1000u:0xa0000u);}
    void CallOriginalCivilianAnimationCommand(U f,U p,U a){Check(f==0x3333u&&p==0x20100u&&a==0x7000ff90u&&ReadWord(a)==0x7654u&&ReadWord(a+4u)==2u&&ReadWord(a+8u)==63u&&!ReadWord(a+12u)&&ReadWord(a+16u)==0x7f7fffff);++commands;}
    void CallOriginalCivilianAnimationWord(U f,U p,U a){Check(f==0x4444u&&p==0x20100u&&a==0x2345u);}
    U TrackOriginalCivilianResource(U t,U p){Check(t==0x450d8u&&p==0x20000u);++tracked;return 0x5555u;}
    void SelectOriginalCivilianAnimation(U p,U id){Check(p==0x20100u&&id==0x100u);++selected;}
    void UpdateOriginalCivilianCategory(U manager,U p,U bits){Check(manager==0x50000u&&p==0x20000u&&bits==0x00840001u);++category;WriteWord(p+20u,bits);}
    void CallOriginalCivilianResourceReady(U f,U p){Check(f==0x1111u&&p==0x20000u);++ready;}
    U CallCivilianComponentGate(U p){Check(p==0x41000u);return 1u;}
    U AllocateVmValue(U,U){std::abort();}
    U CallOriginalCivilianResourceClock(U,U,U){std::abort();}
  };
  constexpr U p=0x20000u,view=0x7000ffb0u,animation=0x7000ff90u;
  const auto check=Ops::Check;
  for(U mode=0;mode<16u;++mode){
    Ops o;const bool nonzero=bool(mode&1u),secondary=bool(mode&2u),parent=bool(mode&4u),member=bool(mode&8u);
    o.m={{p,0x40000u},{0x4007cu,0x1111u},{0x82e680c0u,0x41000u},{p+244u,0x80200u},{p+228u,0x80300u},{p+236u,0x80400u},{0x82e4fd14u,255u},{p+12u,0u},{p+116u,parent?0x81000u:0u},{p+120u,0x1112u},
      {0x8301cu,0x90001u},{0x8311cu,0x92000u},{0x92000u,0x91000u},{0x90044u,0x7654u},{0x90048u,0x2345u},{0x90058u,secondary?0x4567u:0u},{0x90070u,0x93000u},{0x92ffcu,1u},{0x93000u,0x100u},
      {p+256u,0x44000u},{0x4402cu,0x3333u},{0x44034u,0x4444u},{0x82e4fe1cu,0x45000u},{0x82e31088u,0u},{p+16u,member?0u:0x40000000u},{p+20u,1u},{p+96u,0x50000u},
      {0xa0000u,0xa2001u},{0xa2000u,0xa3000u},{0xa3000u,0xa4000u},{0xa300cu,0xa0010u},{0xa0010u,0xa2010u},{0xa2010u,0xa2020u},{0xa2020u,0xa3010u},{0xa3010u,0xa4200u},{0xa301cu,0u},
      {0xa1000u,0xa2101u},{0xa2100u,0xa3100u},{0xa3100u,0xa4100u},{0xa310cu,0u},{0x820005a0u,0u},{0x820006e4u,0x7f7fffff},{0x82000428u,0x3f800000u}};
    o.refs={{0x80200u,1u},{0x80300u,1u},{0x80400u,1u}};
    const auto name=[&](U a,const char* s){for(;;++a,++s){o.WriteByte(a,static_cast<U>(*s));if(!*s)break;}};
    name(0x82008ed8u,"bruceclasslib::CivilianInfo");name(0x82008eb0u,"bruceclasslib::CivilianAnimations");name(0xa4000u,"not-a-match");name(0xa4200u,"bruceclasslib::CivilianInfo");name(0xa4100u,"bruceclasslib::CivilianAnimations");
    for(U i=0;i<12u;i+=4u)o.WriteWord(p+80u+i,0x3f800000u+i);
    InitializeOriginalCivilianResource(p,nonzero?0x12345678u:0u,view,animation,o);
    check(o.prepared==1u&&o.ready==1u);
    if(!nonzero){check(!o.loaded&&!o.commands&&o.refs.at(0x80200u)==1u&&o.ReadByte(0x82e4fd14u)==255u);continue;}
    check(o.loaded==1u+U(secondary)&&o.views==o.loaded&&o.commands==1u&&o.tracked==1u&&o.selected==1u);
    check(o.ReadWord(p+244u)==0x80000u&&o.ReadWord(p+228u)==0x83000u&&o.ReadWord(p+232u)==0x40u&&o.refs.at(0x80200u)==0u&&o.refs.at(0x80300u)==0u&&o.refs.at(0x80000u)==1u&&o.refs.at(0x83000u)==1u);
    if(secondary)check(o.ReadWord(p+236u)==0x83100u&&o.ReadWord(p+240u)==0x40u&&o.refs.at(0x80100u)==0u&&o.refs.at(0x83100u)==1u&&!o.refs.at(0x80400u));
    else check(o.ReadWord(p+236u)==0x80400u&&o.refs.at(0x80400u)==1u);
    check(!o.ReadWord(view+4u)&&o.ReadWord(p+12u)==0x4a18b806u&&!o.ReadByte(0x82e4fd14u)&&o.removed==U(parent)&&o.inserted==U(parent)&&o.category==U(member));
    check(o.ReadWord(p+20u)==0x00840001u&&o.ReadWord(p+836u)==0x5555u);
    for(U i=0;i<12u;i+=4u)check(o.ReadWord(p+816u+i)==o.ReadWord(p+80u+i));
  }
}
