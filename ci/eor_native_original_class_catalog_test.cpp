#include "eor_original_class_catalog.h"
#include <array>
#include <cassert>
#include <stdexcept>
using namespace hulk::eor::reflection;
namespace {
OriginalClassSourceRecord row(std::uint32_t c,std::uint32_t m,std::string_view n,std::uint32_t p){
 auto h=ClassNameHash(n);assert(h);return {c,m,{0x82110030u,0x82110040u,0x82110050u},0u,0x82000420u,*h,p,n};
}
template<class F>void throws(F&&f){bool ok=false;try{f();}catch(const std::invalid_argument&){ok=true;}assert(ok);}
void fixtures(){
 std::array<OriginalClassSourceRecord,2>a{{row(0x821B2000u,0x82E10000u,"EStorable",0x82E10000u),row(0x821B2004u,0x82E10004u,"Child",0x82E10000u)}};
 OriginalClassCatalog c(a);assert(c.Count()==2&&c.Root()->source.name=="EStorable");assert(c.IsA(0x82E10004u,0x82E10000u));
 auto b=a;b[1].name_hash^=1u;throws([&]{OriginalClassCatalog x(b);});
 b=a;b[1].parent_metadata_address=0x82E10008u;throws([&]{OriginalClassCatalog x(b);});
}
}
int main(){
 const OriginalClassCatalog c;assert(c.Count()==715&&c.Root()->source.name=="EStorable"&&c.Root()->source.metadata_address==0x82ED2A90u);
 auto*i=c.FindByName("EInstance");auto*r=c.FindByName("EIRocket");auto*t=c.FindByName("EITwoStageRocket");auto*z=c.FindByName("EZoneStreamManagerLayerGPSMap");auto*q=c.FindByName("ERQuickdata");auto*res=c.FindByName("EResource");
 auto pcEitwo=ClassNameHash("EITwoStageRocket");auto pcGps=ClassNameHash("EZoneStreamManagerLayerGPSMap");
 assert(pcEitwo&&*pcEitwo==0x89621FC3u);assert(pcGps&&*pcGps==0xE6AA88FDu);
 assert(i&&r&&t&&z&&q&&res);assert(c.Parent(*r)==i&&c.Parent(*t)==r&&c.IsA(t->source.metadata_address,i->source.metadata_address));
 assert(z->source.metadata_address==0x82E5A8D4u&&c.Parent(*z)==i);assert(c.Parent(*q)==res&&q->source.registration_word==1u);
 assert(t->source.factory_callsite==0x82C0D970u&&t->source.name_address==0x82045264u);
 assert((t->source.callback_tokens==std::array<std::uint32_t,3>{0x82137280u,0x82124040u,0x82160A30u}));
 std::size_t roots=0;for(const auto&n:c.Nodes()){if(!c.Parent(n))++roots;assert(c.FindByMetadataAddress(n.source.metadata_address)==&n);}assert(roots==1);fixtures();return 0;
}
