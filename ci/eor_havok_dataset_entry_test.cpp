#include "eor_havok_dataset_entry.h"
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string_view>
#include <vector>
using namespace hulk::eor::havok;
namespace {
void Be16(std::vector<std::byte>& v,std::uint16_t n){v.push_back(static_cast<std::byte>(n>>8u));v.push_back(static_cast<std::byte>(n));}
void Be32(std::vector<std::byte>& v,std::uint32_t n){v.push_back(static_cast<std::byte>(n>>24u));v.push_back(static_cast<std::byte>(n>>16u));v.push_back(static_cast<std::byte>(n>>8u));v.push_back(static_cast<std::byte>(n));}
void Name(std::vector<std::byte>& v,std::string_view s){for(char c:s)v.push_back(static_cast<std::byte>(c));v.push_back(std::byte{0});}
void MustThrow(const std::function<void()>& f){bool threw=false;try{f();}catch(const std::exception&){threw=true;}assert(threw);}
std::vector<std::byte> HavokBody(){std::vector<std::byte> v;Be16(v,0);Be16(v,0);Be16(v,0);Name(v,"p_mis_generator_destroyed");Be32(v,4);v.insert(v.end(),{std::byte{1},std::byte{0x57},std::byte{0xe0},std::byte{0xe0},std::byte{0x57}});return v;}
std::vector<std::byte> MoppBody(){std::vector<std::byte> v;Name(v,"p_mis_generator_havokmopp");Be32(v,3);v.insert(v.end(),{std::byte{1},std::byte{2},std::byte{3}});return v;}
}
int main(){
 auto hb=HavokBody();auto h=DecodeDatasetPackfileEnvelope(hb,DatasetPackfileKind::Havok);
 assert(h.resource_name=="p_mis_generator_destroyed");
 assert((h.version_chain==std::array<std::uint16_t,3>{0,0,0}));
 assert(h.has_allocated_packfile_flag&&h.allocated_packfile&&h.packfile_bytes.size()==4);
 const auto flag=6u+std::string_view("p_mis_generator_destroyed").size()+1u+4u;
 hb[flag]=std::byte{0};auto hn=DecodeDatasetPackfileEnvelope(hb,DatasetPackfileKind::Havok);
 assert(hn.has_allocated_packfile_flag&&!hn.allocated_packfile);
 auto mb=MoppBody();auto m=DecodeDatasetPackfileEnvelope(mb,DatasetPackfileKind::HavokMopp);
 assert(m.resource_name=="p_mis_generator_havokmopp");
 assert(!m.has_allocated_packfile_flag&&m.packfile_bytes.size()==3);
 auto bad=HavokBody();bad[5]=std::byte{1};
 MustThrow([&]{(void)DecodeDatasetPackfileEnvelope(bad,DatasetPackfileKind::Havok);});
 bad=HavokBody();bad[flag]=std::byte{2};
 MustThrow([&]{(void)DecodeDatasetPackfileEnvelope(bad,DatasetPackfileKind::Havok);});
 bad=MoppBody();bad.pop_back();
 MustThrow([&]{(void)DecodeDatasetPackfileEnvelope(bad,DatasetPackfileKind::HavokMopp);});
 bad=MoppBody();bad.push_back(std::byte{0});
 MustThrow([&]{(void)DecodeDatasetPackfileEnvelope(bad,DatasetPackfileKind::HavokMopp);});
 bad=MoppBody();bad[0]=std::byte{1};
 MustThrow([&]{(void)DecodeDatasetPackfileEnvelope(bad,DatasetPackfileKind::HavokMopp);});
 DatasetPackfileLimits lim;lim.max_packfile_bytes=2;
 MustThrow([&]{(void)DecodeDatasetPackfileEnvelope(MoppBody(),DatasetPackfileKind::HavokMopp,lim);});
 lim.max_name_bytes=static_cast<std::size_t>(-1);
 (void)DecodeDatasetPackfileEnvelope(MoppBody(),DatasetPackfileKind::HavokMopp,lim);
 return 0;
}
