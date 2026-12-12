#pragma once
#include <cwchar>

namespace hulkpc::particles::category10 {
inline constexpr wchar_t kAliasIndexSha[] =
    L"95915d2b9fa3ab050ba57806b0b2811f3d3d30206f85e5ee63619854342c82e7";
inline constexpr wchar_t kAliasHavoksSha[] =
    L"8c91cc8f038f4fab2db5c0ff473a8fa458f378fa0a542ab880ea04a02391ba5c";
inline constexpr wchar_t kAliasQuickDataSha[] =
    L"3ab31b75976422a49831ce6c9374532ac73682b2ea2fc219d6bc865540023b72";

inline const wchar_t* AliasArchiveDigest(const wchar_t* name,
                                         const wchar_t* fallback) noexcept {
    if (!name || !fallback) return fallback;
    if (std::wcscmp(name, L"HAVOKS.ARC") == 0) return kAliasHavoksSha;
    if (std::wcscmp(name, L"QUICKDAT.ARC") == 0) return kAliasQuickDataSha;
    return fallback;
}
} // namespace hulkpc::particles::category10
