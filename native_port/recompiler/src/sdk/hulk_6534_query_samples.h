#pragma once
#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace hulk::xex6534 {
// Render-owner only. A slot may be reset only after the old result is
// collected, if any live title query still refers to it.
struct QuerySample {
    uint32_t slot;
    uint64_t submission;
    std::optional<uint64_t> count;
};
using Sample = std::shared_ptr<QuerySample>;

template<class Read>
bool Collect(const Sample& sample, uint64_t completed, Read&& read) {
    if (!sample) return false;
    if (sample->count) return true;
    if (sample->submission > completed) return false;
    auto value = read(sample->slot);
    if (!value) return false;
    sample->count = *value;
    return true;
}
template<class Read>
bool Reusable(const Sample& sample, uint64_t completed, Read&& read) {
    if (!sample) return true;
    if (sample->submission > completed) return false;
    // The pool is the only owner: no title can observe this result.
    return sample.use_count() == 1 || Collect(sample, completed, read);
}
template<class Read>
std::optional<uint32_t> Sum(const std::vector<Sample>& samples, uint64_t completed, Read&& read) {
    uint64_t sum = 0;
    for (const auto& sample : samples) {
        if (!Collect(sample, completed, read)) return {};
        sum += std::min<uint64_t>(*sample->count, UINT32_MAX - sum);
    }
    return uint32_t(sum);
}
}
