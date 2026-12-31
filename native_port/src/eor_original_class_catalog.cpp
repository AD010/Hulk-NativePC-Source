#include "eor_original_class_catalog.h"
#include <algorithm>
#include <stdexcept>
#include <string>
#include <unordered_set>
namespace hulk::eor::reflection {
namespace {
constexpr std::uint32_t db=0x82E10000u,de=0x830F5F9Cu,rb=0x82000400u,re=0x820C16DAu;
constexpr std::uint32_t xb=0x82110000u,xe=0x821B1FC8u,tb=0x821B2000u,te=0x82D6F523u;
constexpr std::array<OriginalClassSourceRecord,OriginalClassCatalog::kUsaRegistrationCount> rows{{
#include "eor_native_original_class_catalog_data.inc"
}};
bool cbvalid(std::uint32_t a){return !(a&3u)&&((a>=xb&&a<xe)||(a>=tb&&a<te));}
[[noreturn]]void bad(const char*s){throw std::invalid_argument(std::string("USA class catalog: ")+s);}
}
OriginalClassCatalog::OriginalClassCatalog():OriginalClassCatalog(rows){}
OriginalClassCatalog::OriginalClassCatalog(std::span<const OriginalClassSourceRecord> rs){
 if(rs.empty())bad("empty table");nodes_.reserve(rs.size());by_name_hash_.reserve(rs.size());by_metadata_.reserve(rs.size());
 std::unordered_set<std::string_view> names;std::unordered_set<std::uint32_t> calls;
 for(const auto&r:rs){
  if(r.factory_callsite<tb||r.factory_callsite>=te||(r.factory_callsite&3u))bad("factory outside .text");
  if(r.metadata_address<db||r.metadata_address>=de||(r.metadata_address&3u))bad("metadata outside .data");
  if(r.parent_metadata_address<db||r.parent_metadata_address>=de||(r.parent_metadata_address&3u))bad("parent outside .data");
  if(r.name_address<rb||r.name_address>=re)bad("name outside .rdata");
  if(r.name.empty()||r.name.find('\0')!=std::string_view::npos)bad("invalid name");
  if(!names.insert(r.name).second||!calls.insert(r.factory_callsite).second)bad("duplicate name or callsite");
  auto h=ClassNameHash(r.name);if(!h||*h!=r.name_hash)bad("name CRC mismatch");
  for(auto c:r.callback_tokens)if(!cbvalid(c))bad("invalid guest callback token");
  nodes_.push_back({r,static_cast<std::size_t>(-1)});
  by_name_hash_.emplace_back(r.name_hash,nodes_.size()-1);by_metadata_.emplace_back(r.metadata_address,nodes_.size()-1);
 }
 auto less=[](const auto&a,const auto&b){return a.first<b.first;};
 std::sort(by_name_hash_.begin(),by_name_hash_.end(),less);std::sort(by_metadata_.begin(),by_metadata_.end(),less);
 for(std::size_t i=1;i<by_name_hash_.size();++i)if(by_name_hash_[i-1].first==by_name_hash_[i].first)bad("CRC collision");
 for(std::size_t i=1;i<by_metadata_.size();++i)if(by_metadata_[i-1].first==by_metadata_[i].first)bad("duplicate meta address");
 for(std::size_t i=0;i<nodes_.size();++i){
  auto p=nodes_[i].source.parent_metadata_address;
  if(p==nodes_[i].source.metadata_address){if(root_index_!=static_cast<std::size_t>(-1))bad("multiple roots");root_index_=i;continue;}
  auto it=std::lower_bound(by_metadata_.begin(),by_metadata_.end(),p,[](const auto&x,std::uint32_t v){return x.first<v;});
  if(it==by_metadata_.end()||it->first!=p)bad("unresolved parent");
  nodes_[i].parent_index=it->second;
 }
 if(root_index_==static_cast<std::size_t>(-1))bad("missing root");
 for(std::size_t i=0;i<nodes_.size();++i){auto at=i;std::size_t steps=0;while(at!=root_index_){at=nodes_[at].parent_index;if(at==static_cast<std::size_t>(-1)||++steps>nodes_.size())bad("cyclic/disconnected graph");}}
 if(rs.size()==kUsaRegistrationCount&&nodes_[root_index_].source.name!="EStorable")bad("root is not EStorable");
}
const OriginalClassNode* OriginalClassCatalog::FindByNameHash(std::uint32_t h)const noexcept{
 auto i=std::lower_bound(by_name_hash_.begin(),by_name_hash_.end(),h,[](const auto&x,std::uint32_t v){return x.first<v;});
 return i==by_name_hash_.end()||i->first!=h?nullptr:&nodes_[i->second];
}
const OriginalClassNode* OriginalClassCatalog::FindByName(std::string_view n)const noexcept{
 auto h=ClassNameHash(n);if(!h)return nullptr;auto*p=FindByNameHash(*h);return p&&p->source.name==n?p:nullptr;
}
const OriginalClassNode* OriginalClassCatalog::FindByMetadataAddress(std::uint32_t a)const noexcept{
 auto i=std::lower_bound(by_metadata_.begin(),by_metadata_.end(),a,[](const auto&x,std::uint32_t v){return x.first<v;});
 return i==by_metadata_.end()||i->first!=a?nullptr:&nodes_[i->second];
}
const OriginalClassNode* OriginalClassCatalog::Parent(const OriginalClassNode&n)const noexcept{
 return FindByMetadataAddress(n.source.metadata_address)!=&n||n.parent_index==static_cast<std::size_t>(-1)?nullptr:&nodes_[n.parent_index];
}
const OriginalClassNode* OriginalClassCatalog::Root()const noexcept{return root_index_==static_cast<std::size_t>(-1)?nullptr:&nodes_[root_index_];}
bool OriginalClassCatalog::IsA(std::uint32_t d,std::uint32_t b)const noexcept{
 auto*dn=FindByMetadataAddress(d);auto*bn=FindByMetadataAddress(b);if(!dn||!bn)return false;auto i=static_cast<std::size_t>(dn-nodes_.data());
 for(std::size_t n=0;n<=nodes_.size();++n){if(i==static_cast<std::size_t>(bn-nodes_.data()))return true;if(nodes_[i].parent_index==static_cast<std::size_t>(-1))return false;i=nodes_[i].parent_index;}return false;
}
}
