#pragma once
// Original manager 00583328 receives file and serialized record byte count.
// Original stream 008059A8 delegates +4 string and +0C byte reads.
// Observe bytes returned by the real loader, never seek back or reread ARC.
#include "Sm3OriginalModelOwner.h"
#include <algorithm>
#include <span>
namespace hulkpc::sm3 {
class OriginalModelReadTrace {
    uint32_t file_{},position_{},end_{};
    bool valid_{};
    std::vector<uint8_t> bytes_;
public:
    static constexpr uint32_t MaxRecord=1024u*1024u;
    void Invalidate() noexcept {valid_=false;}
    bool Valid()const noexcept{return valid_;}
    uint32_t File()const noexcept{return file_;}
    bool Begin(uint32_t file,uint32_t position,uint32_t length) noexcept {
        valid_=false;bytes_.clear();file_=0;position_=end_=0;
        // ftell/SetFilePointer are original 32-bit positions. Reject error
        // sentinels, arithmetic overflow and unbounded diagnostic allocation.
        if(file<0x10000u||length<8||length>MaxRecord||position>0x7fffffffu-length)return false;
        try{bytes_.reserve(length);}catch(...){return false;}
        file_=file;position_=position;end_=position+length;valid_=true;return true;
    }
    // copier must copy the actual native destination after the original
    // read, not supply bytes from a separately opened archive.
    template<class Copier>
    bool Observe(uint32_t file,uint32_t before,uint32_t after,uint32_t requested,
                 uint32_t returned,bool stringRead,bool hasDestination,Copier&& copy) noexcept {
        if(!valid_)return false;
        if(file!=file_||before!=position_||after<before||after>end_||returned!=after-before||
           returned>requested||(!stringRead&&returned!=requested)||
           (stringRead&&(!returned||requested>0x7fffffffu))||(!hasDestination&&returned)){
            Invalidate();return false;
        }
        if(!returned)return true;
        const size_t offset=bytes_.size();
        try {
            bytes_.resize(offset+returned);
            auto dst=std::span<uint8_t>(bytes_).subspan(offset,returned);
            if(!copy(dst)||(stringRead&&(dst.back()!=0||std::find(dst.begin(),dst.end()-1,0)!=dst.end()-1))){
                Invalidate();return false;
            }
        }catch(...){Invalidate();return false;}
        position_=after;return true;
    }
    // Return a view only for the complete, authenticated record. The six
    // version bytes are read by 00604B90 BEFORE the model virtual loader.
    // Caller must keep this trace alive while using the returned view.
    template<class Lookup,class Digest>
    std::span<const uint8_t> Finish(uint32_t file,uint32_t finalPosition,Lookup&& lookup,Digest&& digest) noexcept {
        if(!valid_||file!=file_||position_!=end_||finalPosition!=end_) {Invalidate();return {};}
        Invalidate(); // one-shot result, even on success
        constexpr std::array<uint8_t,6> prefix{1,0,0,0,0,0};
        if(bytes_.size()<8||!std::equal(prefix.begin(),prefix.end(),bytes_.begin()))return {};
        const auto first=bytes_.begin()+6;
        const auto last=std::find(first,first+std::min<size_t>(129,bytes_.size()-6),0);
        if(last==first||last==first+std::min<size_t>(129,bytes_.size()-6)||
           std::any_of(first,last,[](uint8_t v){return v<32||v>126;}))return {};
        try{
            const uint32_t id=OriginalModelNameCrc(std::string(first,last));
            const auto* model=lookup(id);
            std::array<uint8_t,32> actual{};
            if(!id||!model||model->native!=id||!digest(std::span<const uint8_t>(bytes_),actual)||actual!=model->nativeDigest)return {};
        }catch(...){return {};}
        return bytes_;
    }
};
}
