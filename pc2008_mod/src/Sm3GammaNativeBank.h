#pragma once
// Specialized PS bytecode and its own physical binding recipe, never the
// unspecialized PS recipe. The caller supplies an independently pinned hash.
#include "Sm3BindingTable.h"
#include <tuple>
namespace hulkpc::sm3 {
struct GammaNativeRecord {
    uint32_t effect{},ordinal{},mask{},alpha{};
    std::array<uint8_t,32> source{},digest{};
    std::vector<BindingOp> ops;
    std::vector<DWORD> code;
};
class GammaNativeTable {
    std::vector<GammaNativeRecord> rows_;
    static auto Key(const GammaNativeRecord& r) noexcept {
        return std::tuple{r.effect,r.ordinal,r.mask,r.alpha};
    }
public:
    const auto& Rows() const noexcept {return rows_;}
    const GammaNativeRecord* Find(uint32_t e,uint32_t o,uint32_t mask,bool alpha)const noexcept {
        const auto key=std::tuple{e,o,mask,uint32_t(alpha)};
        auto i=std::lower_bound(rows_.begin(),rows_.end(),key,
            [](const auto& r,const auto& k){return Key(r)<k;});
        return i!=rows_.end()&&Key(*i)==key?&*i:nullptr;
    }
    template<class Hash>
    bool Parse(std::span<const uint8_t> b,const BindingTable& base,
               const std::array<uint8_t,32>& baseHash,Hash&& hash) {
        constexpr size_t header=56,rowBytes=96,opBytes=20,count=98;
        if(b.size()<header||b.size()>(64u<<20)||std::memcmp(b.data(),"HSM3GNV1",8))return false;
        auto u=[&](size_t at){return uint32_t(b[at])|uint32_t(b[at+1])<<8|
            uint32_t(b[at+2])<<16|uint32_t(b[at+3])<<24;};
        const uint32_t no=u(16),nc=u(20);
        if(u(8)!=1||u(12)!=count||no>count*256u||
           b.size()!=header+count*rowBytes+size_t(no)*opBytes+nc||
           !std::equal(baseHash.begin(),baseHash.end(),b.begin()+24))return false;
        const size_t opStart=header+count*rowBytes,codeStart=opStart+size_t(no)*opBytes;
        GammaNativeTable v;v.rows_.reserve(count);
        uint32_t nextOp=0,nextCode=0;
        for(size_t at=header;at<opStart;at+=rowBytes){
            GammaNativeRecord r;
            r.effect=u(at);r.ordinal=u(at+4);r.mask=u(at+8);r.alpha=u(at+12);
            std::copy_n(b.data()+at+16,32,r.source.begin());
            std::copy_n(b.data()+at+48,32,r.digest.begin());
            const uint32_t first=u(at+80),n=u(at+84),offset=u(at+88),bytes=u(at+92);
            const auto* p=base.Find(r.effect,r.ordinal);
            if(!p||!r.mask||r.mask>65535u||r.alpha>1||
               (!v.rows_.empty()&&Key(v.rows_.back())>=Key(r))||
               first!=nextOp||n>256||n>no-nextOp||offset!=nextCode||
               bytes<12||bytes>524288||bytes%4||bytes>nc-nextCode)return false;
            const auto* ps=base.Program(r.alpha?p->alpha1:p->alpha0);
            if(!ps||ps->stage!=2||ps->source!=r.source)return false;
            if(r.alpha==1){
                if(v.rows_.empty()||Key(v.rows_.back())!=std::tuple{r.effect,r.ordinal,r.mask,0u})return false;
            }else if(v.rows_.size()%2)return false;
            std::bitset<224> floats;std::bitset<16> textures;uint32_t sourceMask=0;
            for(uint32_t j=0;j<n;++j){
                size_t pos=opStart+size_t(first+j)*opBytes;
                const uint32_t kind=u(pos);
                BindingOp op{static_cast<BindingKind>(kind),u(pos+4),u(pos+8),u(pos+12),u(pos+16)};
                const bool tex=kind>=11;
                if(kind<1||kind>13||kind==2||kind==9||kind==10||op.stage!=2||
                   !Range(op.reg,op.count,tex?16u:224u)||(kind!=1&&op.count!=1))return false;
                if((kind==1&&!Range(op.source,op.count,256))||
                   (kind>=3&&kind<=5&&op.source>=32)||
                   ((kind==6||tex)&&op.source>=16)||
                   ((kind==7||kind==8)&&op.source))return false;
                for(unsigned k=op.reg;k<op.reg+op.count;++k){
                    if(tex){if(textures.test(k))return false;textures.set(k);}
                    else{if(floats.test(k))return false;floats.set(k);}
                }
                if(tex)sourceMask|=1u<<op.source;
                r.ops.push_back(op);
            }
            if(r.mask&~sourceMask)return false;
            auto code=b.subspan(codeStart+offset,bytes);
            std::array<uint8_t,32> digest{};
            if(!hash(code,digest)||digest!=r.digest)return false;
            r.code.resize(bytes/4);
            for(size_t i=0;i<r.code.size();++i)r.code[i]=u(codeStart+offset+4*i);
            if(r.code.front()!=0xffff0300u||r.code.back()!=0xffffu)return false;
            size_t pos=1;
            for(;pos<r.code.size();){
                DWORD t=r.code[pos],op=t&65535u;
                if(op==65535u){if(t!=65535u||pos!=r.code.size()-1)return false;break;}
                unsigned words=op==65534u?(t>>16)&32767u:(t>>24)&15u;
                if((t&0x80000000u)||(op==65534u&&!words)||words>=r.code.size()-pos)return false;
                pos+=1+words;
            }
            if(pos!=r.code.size()-1)return false;
            nextOp+=n;nextCode+=bytes;v.rows_.push_back(std::move(r));
        }
        if(nextOp!=no||nextCode!=nc||v.rows_.size()!=count||v.rows_.back().alpha!=1)return false;
        *this=std::move(v);return true;
    }
};
}
