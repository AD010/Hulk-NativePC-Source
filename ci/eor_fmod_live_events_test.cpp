#include "../native_port/src/eor_fmod_live_events.h"
#include <cassert>
#include <map>
#include <string_view>
using namespace hulk::eor::audio;
static void CheckBoundedNames(){
  std::array<std::byte,8192> bytes{};
  const auto put=[&](uint32_t at,std::string_view name){
    for(char c:name)bytes[at++]=std::byte(static_cast<unsigned char>(c));
    bytes[at]=std::byte{0};
  };
  size_t calls=0;
  auto read=[&](uint32_t at,std::byte* dst,size_t n){
    ++calls;
    if(at>=bytes.size()||n>bytes.size()-at)return false;
    // A read must not cross a source memory page.
    assert(n<=4096u-(at&4095u));
    std::copy_n(bytes.data()+at,n,dst);return true;
  };
  put(128,"destruction_event");
  assert(ReadLiveFmodName(128,read)=="destruction_event"&&calls==1);
  calls=0;put(4093,"boundary");
  assert(ReadLiveFmodName(4093,read)=="boundary"&&calls==2);
  put(200,"cue");calls=0;
  auto limited=[&](uint32_t at,std::byte* dst,size_t n){
    if(at<200||at>204||n>204-at){++calls;return false;}
    return read(at,dst,n);
  };
  assert(ReadLiveFmodName(200,limited)=="cue"&&calls==5);
  assert(!ReadLiveFmodName(0,read));
  assert(!ReadLiveFmodName(UINT32_MAX,read));
  bytes[300]=std::byte{0x7f};assert(!ReadLiveFmodName(300,read));
  std::fill_n(bytes.data()+512,256,std::byte{'a'});
  assert(!ReadLiveFmodName(512,read));
}
int main(){
  CheckBoundedNames();
  std::map<uint32_t,std::byte> mem;
  auto put=[&](uint32_t a,uint32_t x){for(unsigned i=0;i<4;++i)mem[a+i]=std::byte(x>>(24-8*i));};
  auto str=[&](uint32_t a,const char* s){do{mem[a++]=std::byte(*s);}while(*s++);};
  auto read=[&](uint32_t a,std::byte* p,size_t n){for(size_t i=0;i<n;++i){auto it=mem.find(a+static_cast<uint32_t>(i));if(it==mem.end())return false;p[i]=it->second;}return true;};
  put(0x1000,kUsaEventSystemVtable);put(kUsaEventSystemVtable+8,kUsaEventSystemUpdate);put(0x1000+160,1);put(0x1000+28,7);
  put(0x1000+124,0x2004);put(0x2004,0x1000+124);put(0x2000,0x82089848);put(0x2000+16,0x8000);str(0x8000,"project");
  put(0x2000+64,0x3000+44);put(0x3000+44,0x2000+64);put(0x3000+52,0x3000);
  put(0x3000,0x82089270);put(0x3000+312,0x1000);put(0x3000+68,0x4000);put(0x3000+84,0x8100);str(0x8100,"event");
  put(0x4000,0x820894a8);put(0x4000+44,0x2000);put(0x4000+16,0x8200);str(0x8200,"preload");
  put(0x3000+344,0x5004);put(0x5004,0x3000+344);put(0x5000,0x82089328);put(0x5000+44,0x3000);put(0x5000+16,0x6000);put(0x5000+20,0x3f000000);
  put(0x6000+4,0x8300);str(0x8300,"Intensity");put(0x6000+12,0x40000000);put(0x6000+16,0x40800000);
  put(0x3000+20,0);put(0x3000+24,0);put(0x3000+32,0);put(0x3000+264,123);
  put(0x3000+332,0x9000);put(0x9000,0x3000+332);put(0x9000+12,0x3000);
  put(0x9000+84,0xa000);put(0xa000,0x9000+84);put(0xa000+16,0x9000);
  put(0xa000+120,0xa000+120);put(0xa000+20,8);put(0xa000+36,0xb000);put(0xa000+76,0);put(0xa000+12,0xc000);put(0xa000+48,1);
  put(0xc000+4,0xd000);put(0xd000+76,2);put(0xd000+84,0xe000);put(0xd000+12,0xf000);str(0xf000,"sample");
  put(0xe000+24,0);put(0xe000+28,75);
  auto s=CaptureLiveFmodEvents(0x1000,read);assert(s&&s->size()==1);const auto& e=s->front();
  assert(e.owner==0x3000&&e.project=="project"&&e.group=="preload"&&e.name=="event");
  assert(e.parameters.size()==1&&e.parameters[0].name=="Intensity"&&e.parameters[0].physical==3.f);
  assert(e.start_stamp==123&&e.cues_complete&&e.cues.size()==1);
  assert(e.cues[0].definition=="sample"&&e.cues[0].variant==1&&e.cues[0].weight==75);
  auto root_start=[](uint32_t event,uint32_t stamp,uint32_t node,uint32_t parent,uint32_t channel,uint32_t def)
      ->std::optional<LiveFmodSelectedOrdinal>{
    if(event==0x3000&&stamp==123&&node==0xa000&&!parent&&channel==0xb000&&def==0xd000)
      return LiveFmodSelectedOrdinal{1,42};
    return {};
  };
  s=CaptureLiveFmodEvents(0x1000,read,root_start);
  assert(s&&s->front().cues.size()==1&&s->front().cues[0].start_serial==42);
  put(0xa000+48,0);
  s=CaptureLiveFmodEvents(0x1000,read,root_start);
  assert(s&&s->front().cues[0].variant==1&&s->front().cues[0].start_serial==42);
  put(0xa000+48,2);s=CaptureLiveFmodEvents(0x1000,read);assert(s&&!s->front().cues_complete);put(0xa000+48,1);
  put(0xa000+76,0x1234);s=CaptureLiveFmodEvents(0x1000,read);assert(s&&!s->front().cues_complete);put(0xa000+76,0);
  // Two children share the same source definition but own different channels.
  put(0xa000+120,0x13000);put(0x13000,0x14000);put(0x14000,0xa000+120);
  for(uint32_t child:{0x13000u,0x14000u}){
    put(child+16,0x9000);put(child+76,0xa000);put(child+20,8);put(child+36,child+0x1000);put(child+12,0xc000);
  }
  s=CaptureLiveFmodEvents(0x1000,read);assert(s&&!s->front().cues_complete&&s->front().cues.empty());
  assert(s->front().cue_channels_complete&&s->front().unresolved_channels.size()==3);
  // Supply independent start-time observations for two children. A later
  // mutation of the shared parent index must not change either child's cue.
  put(0xe000,0);put(0xe000+4,25);
  auto selection=[](uint32_t event,uint32_t stamp,uint32_t node,uint32_t parent,uint32_t channel,uint32_t def)->std::optional<LiveFmodSelectedOrdinal>{
    if(event!=0x3000||stamp!=123||parent!=0xa000||def!=0xd000||channel!=node+0x1000)return {};
    if(node==0x13000)return LiveFmodSelectedOrdinal{0,1};
    if(node==0x14000)return LiveFmodSelectedOrdinal{1,2};
    return {};
  };
  put(0xa000+48,0);s=CaptureLiveFmodEvents(0x1000,read,selection);
  assert(s&&s->front().cue_channels_complete&&s->front().cues.size()==2);
  assert(s->front().cues[0].start_serial==1&&s->front().cues[1].start_serial==2);
  assert(s->front().cues[0].variant==0&&s->front().cues[1].variant==1);
  put(0xa000+48,1);s=CaptureLiveFmodEvents(0x1000,read,selection);
  assert(s&&s->front().cues[0].variant==0&&s->front().cues[1].variant==1);
  put(0x13000+36,0x17000);s=CaptureLiveFmodEvents(0x1000,read,selection);
  assert(s&&s->front().cues.size()==1&&s->front().cues[0].instance_owner==0x14000);
  put(0x13000+36,0x14000);
  put(0x3000+264,124);s=CaptureLiveFmodEvents(0x1000,read,selection);
  assert(s&&s->front().cues.empty());put(0x3000+264,123);
  put(0xd000+76,1);put(0xe000,0);put(0xe000+4,100);
  s=CaptureLiveFmodEvents(0x1000,read);assert(s&&!s->front().cues_complete&&s->front().cues.size()==2);
  assert(s->front().cues[0].variant==0&&s->front().cues[1].variant==0);
  assert(s->front().cues[0].channel!=s->front().cues[1].channel);
  put(0x14000,0x13000);s=CaptureLiveFmodEvents(0x1000,read);assert(s&&!s->front().cues_complete&&!s->front().cue_channels_complete&&s->front().cues.empty());
  put(0xa000+120,0xa000+120);put(0xd000+76,2);
  // A child may also be listed as a project root; visit it only once.
  put(0x3000+20,1);put(0x3000+24,0x11000);put(0x11000,0x12000);
  put(0x12000,0x82089270);put(0x12000+20,0);put(0x12000+24,0);put(0x12000+32,0x3000);
  put(0x12000+312,0x1000);put(0x12000+68,0x4000);put(0x12000+264,124);
  put(0x12000+332,0x12000+332);put(0x12000+344,0x12000+344);
  s=CaptureLiveFmodEvents(0x1000,read);assert(s&&s->size()==2&&s->front().owner==0x12000&&s->front().parent_owner==0x3000&&s->front().name=="event");
  put(0x12000+20,1);put(0x12000+24,0x11004);put(0x11004,0x3000);assert(!CaptureLiveFmodEvents(0x1000,read));
  put(0x12000+20,0);put(0x3000+20,0);
  put(0x5000+20,0x7fc00000);assert(!CaptureLiveFmodEvents(0x1000,read));put(0x5000+20,0);
  put(0x4000+44,0x7000);assert(!CaptureLiveFmodEvents(0x1000,read));put(0x4000+44,0x2000);
  put(0x3000+44,0x3000+44);assert(!CaptureLiveFmodEvents(0x1000,read));put(0x3000+44,0x2000+64);
  put(0x2000+64,0x2000+64);s=CaptureLiveFmodEvents(0x1000,read);assert(s&&s->empty());
  put(0x2004,0x2004);assert(!CaptureLiveFmodEvents(0x1000,read));
}
