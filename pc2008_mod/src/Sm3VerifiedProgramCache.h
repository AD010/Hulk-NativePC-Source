#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <list>
#include <vector>
#include <utility>

namespace hulkpc::sm3 {
// CPU-only cache of already authenticated program bytes. Its lifetime is
// one opened ABI/program root, not one COM device or draw transaction.
// Loader must verify the original source's pinned bytecode digest.
template<class Word, std::size_t Capacity=32>
class VerifiedProgramCache {
    static_assert(sizeof(Word)==4&&Capacity>0);
    struct Entry { uint32_t index; std::vector<Word> words; };
    std::list<Entry> entries_;
public:
    void Clear() noexcept { entries_.clear(); }
    std::size_t Size() const noexcept { return entries_.size(); }
    template<class Loader>
    const std::vector<Word>* Get(uint32_t index,Loader&& load) {
        auto it=std::find_if(entries_.begin(),entries_.end(),[&](const Entry& e){return e.index==index;});
        if(it!=entries_.end()){
            entries_.splice(entries_.begin(),entries_,it);
            return &entries_.front().words;
        }
        std::vector<Word> words;
        if(!std::forward<Loader>(load)(index,words)||words.size()<3||words.size()>524288u/sizeof(Word))return nullptr;
        // Publish only after verification and successful allocation.
        entries_.push_front({index,std::move(words)});
        if(entries_.size()>Capacity)entries_.pop_back();
        return &entries_.front().words;
    }
};
}
