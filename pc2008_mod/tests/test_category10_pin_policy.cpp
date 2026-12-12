#include "Category10PinPolicy.h"
#include <cassert>
#include <cwchar>

int main() {
    using hulkpc::particles::category10::AliasArchiveDigest;
    const wchar_t* fallback = L"base-generation-pin";
    assert(std::wcscmp(AliasArchiveDigest(L"HAVOKS.ARC", fallback),
                       hulkpc::particles::category10::kAliasHavoksSha) == 0);
    assert(std::wcscmp(AliasArchiveDigest(L"QUICKDAT.ARC", fallback),
                       hulkpc::particles::category10::kAliasQuickDataSha) == 0);
    assert(AliasArchiveDigest(L"MODELS.ARC", fallback) == fallback);
    assert(AliasArchiveDigest(L"DATASETS.ARC", fallback) == fallback);
    assert(AliasArchiveDigest(nullptr, fallback) == fallback);
    assert(AliasArchiveDigest(L"HAVOKS.ARC", nullptr) == nullptr);
    assert(std::wcscmp(hulkpc::particles::category10::kAliasIndexSha,
                       L"95915d2b9fa3ab050ba57806b0b2811f3d3d30206f85e5ee63619854342c82e7") == 0);
    return 0;
}
