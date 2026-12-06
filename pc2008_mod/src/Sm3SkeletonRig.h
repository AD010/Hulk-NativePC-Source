#pragma once
#include "Sm3BoneMatrixArray.h"
#include <algorithm>
#include <string>
#include <vector>
#include <set>
#include <utility>

namespace hulkpc::sm3 {
// Serialized skeleton fields recovered by stage_pc_skeleton_archive.py.
// Exact comparison, not a floating-point tolerance or a name-only match.
enum class SkeletonEndian { Little, Big };
struct SkeletonBoneState {
    uint32_t parent{};
    std::vector<uint32_t> children;
    std::array<uint32_t,7> transform{};
    uint8_t flag{};
    std::array<uint32_t,32> matrices{};
    std::string name;
    bool operator==(const SkeletonBoneState&)const=default;
};
struct SkeletonRigState {
    std::string name;
    std::vector<SkeletonBoneState> bones;
};
inline uint32_t SkeletonNameKey(const std::string& name)noexcept {
    uint32_t crc=0xffffffffu;
    for(unsigned char c:name){
        if(c>='a'&&c<='z')c=static_cast<unsigned char>(c-32);
        crc^=c;for(unsigned i=0;i<8;++i)crc=(crc>>1)^((crc&1u)?0xedb88320u:0u);
    }
    return ~crc;
}
inline bool DecodeSkeletonRig(std::span<const uint8_t> bytes,SkeletonEndian endian,uint32_t key,SkeletonRigState& output){
    if((endian!=SkeletonEndian::Little&&endian!=SkeletonEndian::Big)||!key||bytes.size()<29||bytes.size()>(4u<<20))return false;
    size_t at=0;
    auto word=[&](uint32_t& v){
        if(bytes.size()-at<4)return false;
        v=0;for(unsigned j=0;j<4;++j)v|=uint32_t(bytes[at+j])<<(8*(endian==SkeletonEndian::Little?j:3-j));
        at+=4;return true;
    };
    auto string=[&](std::string& v){
        const size_t first=at;
        while(at<bytes.size()&&at-first<240&&bytes[at]){
            if(bytes[at]<32||bytes[at]>=127)return false;
            ++at;
        }
        if(at==first||at==bytes.size()||at-first>=240||bytes[at])return false;
        v.assign(reinterpret_cast<const char*>(bytes.data()+first),at-first);++at;return true;
    };
    auto floats=[&](auto& array){for(auto& v:array)if(!word(v)||!std::isfinite(std::bit_cast<float>(v)))return false;return true;};
    SkeletonRigState next;uint32_t count=0;
    if(!string(next.name)||(SkeletonNameKey(next.name)!=key&&!(key==0x21e3a96cu&&next.name=="hulk_front-end_model"))||
       !word(count)||count>4096||count>(bytes.size()-at)/166)return false;
    next.bones.resize(count);
    std::vector<std::vector<uint32_t>> derived(count);
    for(uint32_t i=0;i<count;++i){
        auto& bone=next.bones[i];uint32_t children=0;
        if(!word(bone.parent)||(i?bone.parent>=i:bone.parent!=0xffffffffu)||!word(children)||children>count||children>(bytes.size()-at)/4)return false;
        if(i)derived[bone.parent].push_back(i);
        bone.children.resize(children);
        for(auto& c:bone.children)if(!word(c)||c<=i||c>=count)return false;
        if(!floats(bone.transform)||at==bytes.size())return false;
        bone.flag=bytes[at++];if(bone.flag>1||!floats(bone.matrices)||!string(bone.name))return false;
    }
    for(uint32_t i=0;i<count;++i)if(derived[i]!=next.bones[i].children)return false;
    // Bounds and attachments must be structurally valid, but are not part
    // of the bone-only identity. They remain separate resource obligations.
    std::array<uint32_t,5> bounds{};uint32_t attachments=0;
    if(!floats(bounds)||!word(attachments)||attachments>4096)return false;
    std::set<uint32_t> seen;
    for(uint32_t i=0;i<attachments;++i){
        uint32_t id=0,parent=0;std::string name;std::array<uint32_t,16> matrix{};
        if(!word(id)||!string(name)||SkeletonNameKey(name)!=id||!seen.insert(id).second||!word(parent)||parent>=count||!floats(matrix))return false;
    }
    if(at!=bytes.size())return false;
    output=std::move(next);return true;
}
// Call with exact serialized resources selected by the two proven skeleton
// owners; this does not establish the live skeleton pointer or Draw epoch.
class ExactSkeletonRig {
    uint32_t pc_{},source_{},count_{};
public:
    uint32_t Count()const noexcept{return count_;}
    bool Matches(uint32_t pc,uint32_t source,std::span<const uint16_t> palette)const noexcept {
        return count_&&pc==pc_&&source==source_&&!palette.empty()&&palette.size()<=BoneMatrixCapacity&&
            std::all_of(palette.begin(),palette.end(),[&](auto b){return b<count_;});
    }
    template<class Digest>
    bool Authenticate(uint32_t pc,uint32_t source,std::span<const uint8_t> pcBytes,std::span<const uint8_t> sourceBytes,
        const std::array<uint8_t,32>& pcHash,const std::array<uint8_t,32>& sourceHash,Digest&& digest){
        pc_=source_=count_=0;
        std::array<uint8_t,32> hash{};SkeletonRigState a,b;
        if(!digest(pcBytes,hash)||hash!=pcHash||!digest(sourceBytes,hash)||hash!=sourceHash||
           !DecodeSkeletonRig(pcBytes,SkeletonEndian::Little,pc,a)||!DecodeSkeletonRig(sourceBytes,SkeletonEndian::Big,source,b)||
           a.bones.empty()||a.bones!=b.bones)return false;
        pc_=pc;source_=source;count_=static_cast<uint32_t>(a.bones.size());return true;
    }
};
}
