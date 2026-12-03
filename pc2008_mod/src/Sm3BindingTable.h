#pragma once
// Bounded little-endian reader for HSM3ABI1. Bytecode/source SHA witnesses
// must be checked by the bank loader before creating any shader object.
#include "Sm3PassBinding.h"
#include <algorithm>
#include <cstddef>
#include <map>
#include <optional>
#include <set>

namespace hulkpc::sm3 {
struct ProgramRecord {
    std::array<uint8_t,32> source{},bytecode{};
    uint32_t stage{},variant{},first{},count{};
};
struct PassRecord { uint32_t effect{},ordinal{},vs{},alpha0{},alpha1{}; };

class BindingTable {
    std::vector<ProgramRecord> programs_;
    std::vector<BindingOp> ops_;
    std::map<std::pair<uint32_t,uint32_t>,PassRecord> passes_;
public:
    size_t ProgramCount()const noexcept{return programs_.size();}
    size_t PassCount()const noexcept{return passes_.size();}
    size_t OperationCount()const noexcept{return ops_.size();}
    const ProgramRecord* Program(size_t i)const noexcept{return i<programs_.size()?&programs_[i]:nullptr;}
    const PassRecord* Find(uint32_t effect,uint32_t ordinal)const noexcept{
        const auto it=passes_.find({effect,ordinal});return it==passes_.end()?nullptr:&it->second;
    }
    std::span<const BindingOp> Operations(size_t i)const noexcept{
        const auto* p=Program(i);return p?std::span<const BindingOp>(ops_).subspan(p->first,p->count):std::span<const BindingOp>{};
    }
    bool Parse(std::span<const uint8_t> bytes) {
        constexpr size_t header=24,programSize=80,passSize=20,opSize=20;
        if(bytes.size()<header||std::memcmp(bytes.data(),"HSM3ABI1",8))return false;
        const auto u=[&](size_t p){return uint32_t(bytes[p])|(uint32_t(bytes[p+1])<<8)|
                                      (uint32_t(bytes[p+2])<<16)|(uint32_t(bytes[p+3])<<24);};
        const uint32_t np=u(12),nr=u(16),no=u(20);
        if(u(8)!=1||np!=7791||nr!=2597||no>np*256u||
           bytes.size()!=header+size_t(np)*programSize+size_t(nr)*passSize+size_t(no)*opSize)return false;
        BindingTable tmp;
        tmp.programs_.reserve(np);tmp.ops_.reserve(no);
        size_t cursor=header;uint32_t next=0;
        std::set<std::pair<std::array<uint8_t,32>,uint32_t>> identities;
        for(uint32_t i=0;i<np;++i,cursor+=programSize){
            ProgramRecord p;
            std::copy_n(bytes.data()+cursor,32,p.source.data());
            std::copy_n(bytes.data()+cursor+32,32,p.bytecode.data());
            p.stage=u(cursor+64);p.variant=u(cursor+68);p.first=u(cursor+72);p.count=u(cursor+76);
            if(!((p.stage==1&&p.variant==0)||(p.stage==2&&(p.variant==1||p.variant==2)))||
               p.first!=next||p.count>256||p.count>no-next||
               !identities.emplace(p.source,p.variant).second)return false;
            next+=p.count;tmp.programs_.push_back(p);
        }
        if(next!=no)return false;
        std::vector<bool> used(np);
        for(uint32_t i=0;i<nr;++i,cursor+=passSize){
            PassRecord p{u(cursor),u(cursor+4),u(cursor+8),u(cursor+12),u(cursor+16)};
            if(p.vs>=np||p.alpha0>=np||p.alpha1>=np||p.vs==p.alpha0||p.vs==p.alpha1||
               p.alpha0==p.alpha1||used[p.vs]||used[p.alpha0]||used[p.alpha1])return false;
            const auto& v=tmp.programs_[p.vs];const auto& a=tmp.programs_[p.alpha0];const auto& b=tmp.programs_[p.alpha1];
            if(v.stage!=1||a.stage!=2||b.stage!=2||a.variant!=1||b.variant!=2||a.source!=b.source||
               !tmp.passes_.emplace(std::make_pair(p.effect,p.ordinal),p).second)return false;
            used[p.vs]=used[p.alpha0]=used[p.alpha1]=true;
        }
        if(std::find(used.begin(),used.end(),false)!=used.end())return false;
        for(const auto& p:tmp.programs_){
            std::bitset<256> floats;std::bitset<16> samplers;
            for(uint32_t i=0;i<p.count;++i,cursor+=opSize){
                uint32_t kind=u(cursor);BindingOp op{static_cast<BindingKind>(kind),u(cursor+4),u(cursor+8),u(cursor+12),u(cursor+16)};
                if(kind<1||kind>13||op.stage!=p.stage)return false;
                bool tex=kind==2||kind>=11;const bool vs=p.stage==1;
                if(!Range(op.reg,op.count,tex?(vs?4:16):(vs?256:224))||(kind!=1&&op.count!=1))return false;
                if(kind==1&&!Range(op.source,op.count,256))return false;
                if(kind==2&&(!vs||op.reg!=3||op.source))return false;
                if(kind>=3&&kind<=5&&op.source>=32)return false;
                if((kind==6||kind>=11)&&op.source>=(vs?4u:16u))return false;
                if((kind==7||kind==8)&&vs)return false;
                if((kind==9||kind==10)&&!vs)return false;
                if(kind>=7&&kind<=10&&op.source)return false;
                for(unsigned j=op.reg;j<op.reg+op.count;++j){
                    if(tex){if(samplers.test(j))return false;samplers.set(j);}
                    else{if(floats.test(j))return false;floats.set(j);}
                }
                tmp.ops_.push_back(op);
            }
        }
        if(cursor!=bytes.size())return false;
        *this=std::move(tmp);return true;
    }
    bool PairOperations(uint32_t effect,uint32_t ordinal,bool alpha,std::vector<BindingOp>& out)const{
        const auto* p=Find(effect,ordinal);if(!p)return false;
        auto v=Operations(p->vs),s=Operations(alpha?p->alpha1:p->alpha0);
        std::vector<BindingOp> candidate(v.begin(),v.end());
        candidate.insert(candidate.end(),s.begin(),s.end());
        out=std::move(candidate);return true;
    }
};
}
