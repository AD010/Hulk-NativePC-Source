#pragma once
#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <span>
#include <utility>
#include <vector>

namespace hulkpc::sm3 {
// Recovered source-side runs, not FXC physical registers. One source slot
// occupies 16 bytes; texture and boolean slots are not float vectors.
struct MaterialRun {
    uint32_t stage, registerSet, group, slot, reg, count, nameCrc;
};
struct MaterialPass {
    std::array<uint32_t,3> slots;
    uint32_t first, count;
};
class MaterialRuns {
    std::map<std::pair<uint32_t,uint32_t>,MaterialPass> passes_;
    std::vector<MaterialRun> runs_;
public:
    bool Parse(std::span<const uint8_t> b) {
        if(b.size()<20||std::memcmp(b.data(),"HSM3MAT1",8))return false;
        auto u=[&](size_t p){return uint32_t(b[p])|(uint32_t(b[p+1])<<8)|(uint32_t(b[p+2])<<16)|(uint32_t(b[p+3])<<24);};
        const auto n=u(12),r=u(16);
        if(u(8)!=1||n!=2597||r!=27132||b.size()!=20+size_t(n)*28+size_t(r)*28)return false;
        MaterialRuns temp;size_t pos=20;uint32_t next=0;
        std::vector<MaterialPass> order;order.reserve(n);temp.runs_.reserve(r);
        for(unsigned i=0;i<n;++i,pos+=28){
            MaterialPass p{{u(pos+8),u(pos+12),u(pos+16)},u(pos+20),u(pos+24)};
            if(p.slots[0]!=83||p.slots[1]>4095||p.slots[2]!=34||p.first!=next||p.count>r-next||
               !temp.passes_.emplace(std::make_pair(u(pos),u(pos+4)),p).second)return false;
            next+=p.count;order.push_back(p);
        }
        if(next!=r)return false;
        for(const auto& p:order){
            std::array<std::array<std::bitset<256>,3>,2> used{};
            for(unsigned i=0;i<p.count;++i,pos+=28){
                MaterialRun v{u(pos),u(pos+4),u(pos+8),u(pos+12),u(pos+16),u(pos+20),u(pos+24)};
                if(v.stage<1||v.stage>2||v.group>3||!v.count)return false;
                unsigned kind,limit;
                switch(v.registerSet){
                case 0:kind=0;limit=16;break;
                case 2:kind=1;limit=v.stage==1?256:224;break;
                case 3:kind=2;limit=v.stage==1?4:16;break;
                default:return false;
                }
                const unsigned bound=v.group==3?1:p.slots[v.group];
                if(v.slot>=bound||v.count>bound-v.slot||v.reg>=limit||v.count>limit-v.reg)return false;
                if(v.group==3&&(v.stage!=2||v.registerSet!=2||v.reg!=0||v.slot!=0||v.count!=1))return false;
                auto& mask=used[v.stage-1][kind];
                for(unsigned k=v.reg;k<v.reg+v.count;++k){if(mask.test(k))return false;mask.set(k);}
                temp.runs_.push_back(v);
            }
        }
        *this=std::move(temp);return true;
    }
    size_t PassCount()const noexcept{return passes_.size();}
    size_t RunCount()const noexcept{return runs_.size();}
    const MaterialPass* Find(uint32_t effect,uint32_t ordinal)const noexcept{
        auto it=passes_.find({effect,ordinal});return it==passes_.end()?nullptr:&it->second;
    }
    template<class Predicate>
    bool Matches(Predicate&& predicate)const{
        if(passes_.size()!=2597)return false;
        for(const auto& entry:passes_)if(!predicate(entry.first.first,entry.first.second))return false;
        return true;
    }
    std::span<const MaterialRun> Runs(const MaterialPass& p)const noexcept{
        if(p.first>runs_.size()||p.count>runs_.size()-p.first)return {};
        return std::span<const MaterialRun>(runs_).subspan(p.first,p.count);
    }
};
using RawMaterialSlot=std::array<uint32_t,4>;
struct MaterialBlock {
    std::span<const RawMaterialSlot> slots;
    std::span<const uint8_t> valid;
};
// Populate only float registers witnessed by the recovered pass. Preserve
// untouched register values and validity supplied by the caller. Never mark
// an unwritten register valid and never read sampler/boolean slot as float.
// The fourth block is the separate RenderPixelOffset witness.
template<class Inputs>
bool ApplyMaterialFloats(const MaterialRuns& table,uint32_t effect,uint32_t ordinal,
                         const std::array<MaterialBlock,4>& blocks,Inputs& in) noexcept {
    const auto* p=table.Find(effect,ordinal);if(!p)return false;
    const auto runs=table.Runs(*p);
    for(const auto& r:runs){
        if(r.registerSet!=2)continue;
        const auto& b=blocks[r.group];
        const size_t limit=r.group==3?1:p->slots[r.group];
        if(b.slots.size()!=limit||b.valid.size()!=limit||r.slot>=limit||r.count>limit-r.slot)return false;
        for(unsigned i=0;i<r.count;++i)if(b.valid[r.slot+i]!=1)return false;
    }
    for(const auto& r:runs){
        if(r.registerSet!=2)continue;
        auto& bank=r.stage==1?in.vs:in.ps;auto& mask=r.stage==1?in.vsValid:in.psValid;
        for(unsigned i=0;i<r.count;++i){
            std::memcpy(bank[r.reg+i].data(),blocks[r.group].slots[r.slot+i].data(),16);
            mask.set(r.reg+i);
        }
    }
    return true;
}

// Gather exactly the available source-side float witnesses. An empty block
// is absent, not a zero-filled block. Source-owned registers without a
// witness must invalidate even values already supplied by another caller.
// Execute() subsequently validates the actual native shader read spans.
// No partial mutation on malformed blocks or overlapping source runs.
template<class Inputs>
bool CopyAvailableMaterialFloats(const MaterialPass& p,std::span<const MaterialRun> runs,
                                 const std::array<MaterialBlock,4>& blocks,Inputs& in) noexcept {
    for(unsigned g=0;g<4;++g){
        const auto& b=blocks[g];const size_t n=g==3?1:p.slots[g];
        if(b.slots.empty()&&b.valid.empty())continue;
        if(b.slots.size()!=n||b.valid.size()!=n)return false;
        for(uint8_t valid:b.valid)if(valid>1)return false;
    }
    std::array<std::bitset<256>,2> owned{};
    for(const auto& r:runs){
        if(r.registerSet!=2)continue;
        if(r.stage<1||r.stage>2||r.group>=4||!r.count)return false;
        const size_t n=r.group==3?1:p.slots[r.group];
        const unsigned limit=r.stage==1?256u:224u;
        if(r.slot>=n||r.count>n-r.slot||r.reg>=limit||r.count>limit-r.reg)return false;
        for(unsigned i=0;i<r.count;++i){
            auto& mask=owned[r.stage-1];
            if(mask.test(r.reg+i))return false;
            mask.set(r.reg+i);
        }
    }
    for(const auto& r:runs){
        if(r.registerSet!=2)continue;
        const auto& b=blocks[r.group];
        auto& bank=r.stage==1?in.vs:in.ps;auto& mask=r.stage==1?in.vsValid:in.psValid;
        for(unsigned i=0;i<r.count;++i){
            const unsigned reg=r.reg+i,slot=r.slot+i;
            mask.reset(reg);
            if(b.valid.empty()||b.valid[slot]!=1)continue;
            std::memcpy(bank[reg].data(),b.slots[slot].data(),16);
            mask.set(reg);
        }
    }
    return true;
}
template<class Inputs>
bool ApplyAvailableMaterialFloats(const MaterialRuns& table,uint32_t effect,uint32_t ordinal,
                                 const std::array<MaterialBlock,4>& blocks,Inputs& in) noexcept {
    const auto* p=table.Find(effect,ordinal);if(!p)return false;
    return CopyAvailableMaterialFloats(*p,table.Runs(*p),blocks,in);
}
}
