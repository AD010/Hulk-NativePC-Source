#include "../native_port/src/eor_havok_type_refs.h"
#include <array>
#include <cassert>
using namespace hulk::eor::havok;
struct Section {uint32_t absolute_start,local_fixups;};
struct Pack {size_t header_offset=7;std::array<Section,3> section_table{{{40,32},{72,32},{104,0}}};};
struct Edge {uint32_t from_section,from_offset,to_section,to_offset;bool virt;};
int main(){
  for(bool little:{false,true}){
    Pack p;std::array<std::byte,111> b{};
    auto put=[&](size_t pos,uint32_t v){for(unsigned i=0;i<4;++i)b[pos+i]=std::byte((v>>(8*(little?i:3-i)))&255);};
    put(31,1);put(35,4);put(39,0);put(43,5);
    constexpr char type[]="hkpRigidBody";
    for(size_t i=0;i<sizeof(type);++i)b[52+i]=std::byte(type[i]);
    const auto pred=[](const Edge& e){return e.virt;};
    std::vector<Edge> edges{{1,4,0,5,true},{1,8,1,4,false}};
    auto run=[&]{return DecodeTypeReferences(b,p,edges,little,pred);};
    auto g=run();assert(g.root_virtual_witness&&g.root_name==type&&g.objects.size()==1);
    edges.clear();assert(!run().root_virtual_witness);
    auto reject=[&]{bool failed=false;try{(void)run();}catch(const std::invalid_argument&){failed=true;}assert(failed);};
    edges={{1,4,0,5,true},{1,4,0,5,true}};reject();
    edges={{1,4,0,6,true}};reject();
    edges={{1,32,0,5,true}};reject();
    edges.clear();put(43,32);reject();put(43,5);
    put(31,3);reject();put(31,1);
    for(size_t i=52;i<79;++i)b[i]=std::byte{'A'};
    reject();
  }
}
