#pragma once
#include "eor_original_vm_context_xray_builders.h"
#include <cstdlib>
#include <map>
#include <vector>
#include <array>

inline void TestOriginalVmContextXrayBuilders(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  const auto check=[](bool b){if(!b)std::abort();};
  struct Ops{
    std::map<U,U> m;std::map<U,U> bytes;std::vector<U> events,slots;U resolved=0,executed=0,destroyed=0,handler=0x5000u;
    U ReadWord(U a){return m.at(a);}
    U ReadByte(U a){if(a>=0x9000u&&a<0x9058u)return (m.at(a&~3u)>>((3u-(a&3u))*8u))&255u;return bytes.at(a);}
    U ReadHalf(U a){return m.at(a)>>16u;}
    void WriteWord(U a,U v){m[a]=v;}void WriteByte(U a,U v){bytes[a]=v&255u;}
    U ResolveOriginalScriptMessage(U p,U r){if(p!=0x2000u||r!=0x9030u||m.at(r+4u)!=0x820005e0u||m.at(r+12u)!=2u||m.at(r+16u)!=p||m.at(r+20u)!=0u)std::abort();++resolved;return handler;}
    U GetOriginalScriptMessageManager(){return 0x6000u;}
    U ExecuteOriginalScriptMessage(U manager,U h,U r){
      if(manager!=0x6000u||h!=0x5000u||m.at(r+20u)!=0x2000u||m.at(r+8u)!=0x9008u||m.at(0x9008u)!=0x9020u||m.at(0x900cu)!=0x9010u||m.at(0x9010u)!=0x82000498u||m.at(0x9020u)!=0x82000498u||m.at(0x9014u)!=1u||m.at(0x9024u)!=1u)std::abort();
      ++executed;m.at(r+32u)=0x2000u;return 0x8000u;
    }
    void CallOriginalScriptValueDestroy(U f,U p){if(f!=0x1111u||p!=0x8000u||m.at(p+4u)!=0u)std::abort();++destroyed;}
    void ResetContextOwnerSlot(U p){slots.push_back(p);m.at(p)=0u;}
    U CallOriginalScriptMessage(U id,U context,U p,U arg){events.push_back(id);return BuildOriginalScriptMessage(id,context,p,arg,0x9000u,*this);}
    void F(U a,float v){m[a]=std::bit_cast<U>(v);}
  } ops;
  constexpr U frame=0x1000u,o=0x2000u,config=0x3120u,seed=0x82e31088u,counter=0x82ed29c4u;
  ops.m={{frame+12u,o},{o+1568u,0x3000u},{o+1572u,0x20u},{0x301cu,0x3101u},{o+244u,0x12345678u},{o+16u,0u},{seed,0u},{counter,0xffffffffu},{0x8000u,0x8100u},{0x8004u,1u},{0x8100u,0x1111u}};
  for(U a=0x9000u;a<0x9058u;a+=4u)ops.m[a]=0xdeadbeefu;
  for(U i=0;i<256u;++i){U x=i;for(U j=0;j<8u;++j)x=(x>>1u)^((x&1u)?0xedb88320u:0u);ops.m[0x82e30c68u+4u*i]=x;}
  constexpr char ball[]="StartRadiationBallAttack",burst[]="StartRadiationBurstAttack",spikes[]="StartRadiationSpikesAttack";
  for(U i=0;i<sizeof ball;++i)ops.bytes[0x82042af8u+i]=static_cast<unsigned char>(ball[i]);
  for(U i=0;i<sizeof burst;++i)ops.bytes[0x82042ad8u+i]=static_cast<unsigned char>(burst[i]);
  for(U i=0;i<sizeof spikes;++i)ops.bytes[0x82042ab8u+i]=static_cast<unsigned char>(spikes[i]);
  ops.bytes[o+216u]=2u;ops.bytes[o+1716u]=0u;ops.bytes[o+1717u]=0u;
  for(U off:{80u,84u,88u,756u,760u,764u})ops.F(o+off,0.f);
  ops.F(0x820005a0u,0.f);ops.F(0x82001228u,2.f);ops.F(0x8204aa44u,1.f/32768.f);
  ops.F(config+120u,1.f);ops.F(config+124u,0.f);ops.F(config+128u,0.f);ops.F(config+144u,10.f);
  const auto ball_id=HashOriginalScriptMessageName(0x82042af8u,ops),burst_id=HashOriginalScriptMessageName(0x82042ad8u,ops),spikes_id=HashOriginalScriptMessageName(0x82042ab8u,ops);
  check(ball_id!=burst_id&&burst_id!=spikes_id&&spikes_id!=ball_id);
  check(TryBuildOriginalContextXray(0x8218dc00u,frame,ops)&&ops.events==std::vector<U>{ball_id}&&ops.executed==1u&&ops.destroyed==1u);
  check(ops.bytes.at(o+1717u)==1u&&!ops.bytes.at(o+1716u)&&ops.m.at(counter)==0xffffffffu&&ops.m.at(0x9010u)==0x82001288u&&ops.m.at(0x9020u)==0x82001288u);
  check(ops.slots==std::vector<U>{0x9054u,0x9050u}&&!ops.m.at(0x9050u)&&!ops.m.at(0x9054u));
  check(ops.m.at(0x9048u)==0xdeadbeefu&&ops.m.at(0x904cu)==0xdeadbeefu);
  U h=0x811c9dc5u;for(U v:{ball_id,0x12345678u})for(U shift:{24u,16u,8u,0u})h=(h*0x01000193u)^((v>>shift)&255u);check(ops.m.at(0x902cu)==h);
  // A miss is propagated by message helper, not invented success. The
  // original selector still records its chosen attack flags after a miss.
  ops.handler=0u;ops.F(config+124u,1.f);ops.F(config+128u,0.f);
  check(TryBuildOriginalContextXray(0x8249aca8u,frame,ops)&&ops.events.back()==burst_id&&ops.executed==1u&&ops.resolved==2u&&ops.bytes.at(o+1717u)==1u);
  ops.m.at(o+16u)=0x20000000u;ops.F(config+124u,0.f);ops.F(config+128u,1.f);
  check(TryBuildOriginalContextXray(0x8249aca8u,frame,ops)&&ops.events.back()==spikes_id&&ops.resolved==2u&&ops.bytes.at(o+1716u)==1u&&!ops.bytes.at(o+1717u));
  ops.m.at(o+16u)=0u;ops.handler=0x5000u;ops.m.at(0x8004u)=2u;
  check(BuildOriginalScriptMessage(1u,2u,o,0xffffffffu,0x9000u,ops)&&ops.m.at(0x8004u)==1u&&ops.destroyed==1u&&ops.m.at(0x901cu)==0xffffffffu&&ops.m.at(counter)==0xffffffffu);
  check(!TryBuildOriginalContextXray(0xffffffffu,0u,ops));struct Restricted{} restricted;check(!TryBuildOriginalContextXray(0x8218dc00u,0u,restricted));
}
