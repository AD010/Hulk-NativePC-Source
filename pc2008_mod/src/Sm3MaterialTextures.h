#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

namespace hulkpc::sm3 {
// One already authenticated logical material block, indexed by the original
// effect's 16-byte slots. Native textures must be obtained by the caller
// from the correct device; this never interprets a resource ID as a pointer.
template<class T> struct MaterialTextureBlock {
    std::span<const T> slots;
};
// Apply source group texture runs, not FXC physical sampler numbers.
// An omitted block may only have no texture runs for the selected pass.
// Preserve all supplied constants, and commit sampler arrays only after
// every source slot and destination has been checked.
template<class Table,class Inputs,class T>
bool ApplyMaterialTextures(const Table& table,uint32_t effect,uint32_t ordinal,
                           const std::array<MaterialTextureBlock<T>,3>& blocks,
                           Inputs& in) noexcept {
    const auto* pass=table.Find(effect,ordinal);
    if(!pass)return false;
    auto vertex=in.vertexTextures;
    auto pixel=in.pixelTextures;
    std::array<bool,4> vs{};
    std::array<bool,16> ps{};
    for(const auto& run:table.Runs(*pass)){
        if(run.registerSet!=3)continue;
        if(run.group>=blocks.size()||(run.stage!=1&&run.stage!=2)||!run.count)return false;
        const auto source=blocks[run.group].slots;
        if(source.size()!=pass->slots[run.group]||run.slot>=source.size()||
           run.count>source.size()-run.slot)return false;
        const auto route=[&](auto& dest,auto& used)->bool {
            if(run.reg>=dest.size()||run.count>dest.size()-run.reg)return false;
            for(uint32_t i=0;i<run.count;++i){
                const auto& src=source[run.slot+i];
                auto& dst=dest[run.reg+i];
                if(used[run.reg+i]||!src.valid||!src.texture)return false;
                // A different preexisting sampler witness must not silently
                // be overwritten by the new group. Identical reuse is fine.
                if(dst.valid&&(dst.texture!=src.texture||dst.sampler!=src.sampler))return false;
                dst=src;used[run.reg+i]=true;
            }
            return true;
        };
        if(run.stage==1 ? !route(vertex,vs) : !route(pixel,ps))return false;
    }
    in.vertexTextures=vertex;
    in.pixelTextures=pixel;
    return true;
}
} // namespace hulkpc::sm3
