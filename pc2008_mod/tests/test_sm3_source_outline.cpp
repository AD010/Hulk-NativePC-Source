#include "Sm3SourceOutline.h"
#include <cassert>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <vector>
using namespace hulkpc::sm3;
struct Run {uint32_t stage,registerSet,group,slot,reg,count,nameCrc;};
static uint32_t Word(std::istream& f){
    std::array<uint8_t,4> a{};f.read(reinterpret_cast<char*>(a.data()),4);assert(f);
    return uint32_t(a[0])|uint32_t(a[1])<<8|uint32_t(a[2])<<16|uint32_t(a[3])<<24;
}
static unsigned Exercise(std::span<const uint8_t> d,const std::vector<Run>& runs){
    SourceOutlineLayout l;assert(DecodeSourceOutlineLayout(d,l));
    const OutlineSlot sentinel{0x123u,0x456u,0x789u,0xabcu};
    std::vector<OutlineSlot> slots(l.slots,sentinel);
    std::vector<uint8_t> valid(l.slots,1),widths(l.slots,0);
    OriginalOutlineValues v{{0x80000000,0x3f000000,0x3f800000,0xbf800000},0x3e800000};
    auto prep=[&](const SourceOutlineLayout& layout,const std::vector<Run>& r,const OriginalOutlineValues& value){return PrepareSourceOutline(layout,std::span<const Run>(r),value,slots,valid,widths);};
    assert(prep(l,runs,v));
    for(unsigned i=0;i<l.slots;++i){
        auto expected=i==l.color?v.color:sentinel;
        if(i==l.scale)expected[0]=v.scale;
        assert(slots[i]==expected&&valid[i]==(i!=l.scale)&&widths[i]==(i==l.scale?1:0));
    }
    const auto ss=slots;const auto vv=valid,ww=widths;unsigned rejects=0;
    auto reject=[&](auto layout,const auto& r,const auto& value){assert(!prep(layout,r,value)&&slots==ss&&valid==vv&&widths==ww);++rejects;};
    auto bad=v;bad.scale=0x7fc00000;reject(l,runs,bad);
    for(unsigned j=0;j<4;++j){bad=v;bad.color[j]=0x7f800000;reject(l,runs,bad);}
    auto layout=l;layout.color=layout.scale;reject(layout,runs,v);
    layout=l;layout.slots++;reject(layout,runs,v);
    auto altered=runs;auto i=std::find_if(altered.begin(),altered.end(),[](auto r){return r.nameCrc==OutlineScaleName;});assert(i!=altered.end());i->reg=22;reject(l,altered,v);
    altered=runs;altered.push_back({1,2,1,l.scale,21,1,0x123u});reject(l,altered,v);
    altered=runs;altered.push_back({2,2,0,0,23,1,0x456u});reject(l,altered,v);
    altered=runs;altered.push_back({2,2,1,l.color,23,1,OutlineColorName});reject(l,altered,v);
    altered=runs;altered.erase(std::remove_if(altered.begin(),altered.end(),[](auto r){return r.nameCrc==OutlineColorName;}),altered.end());reject(l,altered,v);
    for(size_t j=0;j<d.size();++j){auto saved=l;assert(!DecodeSourceOutlineLayout(d.first(j),saved)&&saved==l);++rejects;}
    auto bytes=std::vector<uint8_t>(d.begin(),d.end());bytes.push_back(0);auto saved=l;assert(!DecodeSourceOutlineLayout(bytes,saved)&&saved==l);++rejects;
    return rejects;
}
int main(int argc,char** argv){
    std::vector<uint8_t> synthetic(44);synthetic[0]=1;synthetic[4]=2;synthetic[6]=32;
    auto put=[&](unsigned p,uint32_t w){for(unsigned j=0;j<4;++j)synthetic[p+j]=uint8_t(w>>(8*j));};
    put(28,OutlineColorName);put(32,OutlineScaleName);put(36,0x13280400);put(40,0x10220401);
    Exercise(synthetic,{{1,2,1,1,21,1,OutlineScaleName},{2,2,1,0,23,1,OutlineColorName}});
    if(argc==1)return 0;
    assert(argc==2);std::ifstream f(argv[1],std::ios::binary);assert(f);
    std::array<char,8> magic{};f.read(magic.data(),8);assert((magic==std::array<char,8>{'O','U','T','L','F','X','0','1'}));
    assert(Word(f)==152);unsigned rejects=0,low=0,high=0;
    for(unsigned i=0;i<152;++i){const auto effect=Word(f),ordinal=Word(f),size=Word(f),count=Word(f);assert(effect&&ordinal<256&&size<=4124&&count<=256);
        std::vector<uint8_t> d(size);f.read(reinterpret_cast<char*>(d.data()),size);assert(f);
        std::vector<Run> runs;for(unsigned j=0;j<count;++j){Run r{Word(f),Word(f),Word(f),Word(f),Word(f),Word(f),Word(f)};runs.push_back(r);if(r.nameCrc==OutlineScaleName){low+=r.reg==21;high+=r.reg==145;}}
        rejects+=Exercise(d,runs);
    }
    assert(f.peek()==std::char_traits<char>::eof()&&low==120&&high==32);
    std::cout<<"152 outline passes; "<<rejects<<" rejected cases\n";
}
