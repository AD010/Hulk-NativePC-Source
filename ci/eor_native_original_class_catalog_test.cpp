#include "eor_original_class_catalog.h"
#include <array>
#include <cassert>
#include <stdexcept>
using namespace hulk::eor::reflection;

namespace {
constexpr OriginalClassSourceRecord kGeneratedUsaClassRows[] = {
#include "../native_port/src/eor_native_original_class_catalog_data.inc"
};
static_assert(sizeof(kGeneratedUsaClassRows) / sizeof(kGeneratedUsaClassRows[0]) == 715u);

OriginalClassSourceRecord row(
    std::uint32_t callsite,
    std::uint32_t metadata,
    std::string_view name,
    std::uint32_t parent) {
    const auto hash = ClassNameHash(name);
    assert(hash.has_value());
    return {
        callsite,
        metadata,
        {0x82110030u, 0x82110040u, 0x82110050u},
        0u,
        0x82000420u,
        *hash,
        parent,
        name,
    };
}

template <class F>
void throws_invalid(F&& function) {
    bool threw = false;
    try {
        function();
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);
}

void generic_source_validated_catalog() {
    constexpr std::uint32_t root = 0x82E10000u;
    constexpr std::uint32_t child = 0x82E10004u;
    constexpr std::uint32_t leaf = 0x82E10008u;
    const std::array<OriginalClassSourceRecord, 3> rows{{
        row(0x821B2000u, root, "SyntheticRoot", root),
        row(0x821B2004u, child, "SyntheticChild", root),
        row(0x821B2008u, leaf, "SyntheticLeaf", child),
    }};

    const OriginalClassCatalog catalog(rows);
    assert(catalog.Count() == rows.size());
    assert(catalog.Root() != nullptr);
    assert(catalog.Root()->source.name == "SyntheticRoot");
    assert(catalog.FindByName("SyntheticChild") != nullptr);
    assert(catalog.FindByNameHash(*ClassNameHash("SyntheticLeaf")) != nullptr);
    assert(catalog.FindByMetadataAddress(leaf) != nullptr);
    assert(catalog.Parent(*catalog.FindByMetadataAddress(child)) == catalog.Root());
    assert(catalog.IsA(leaf, child));
    assert(catalog.IsA(leaf, root));
    assert(!catalog.IsA(child, leaf));
    assert(catalog.FindByName("NotInCatalog") == nullptr);

    auto invalid = rows;
    invalid[1].name_hash ^= 1u;
    throws_invalid([&] { const OriginalClassCatalog rejected(invalid); });

    invalid = rows;
    invalid[1].parent_metadata_address = 0x82E1000Cu;
    throws_invalid([&] { const OriginalClassCatalog rejected(invalid); });

    invalid = rows;
    invalid[1].callback_tokens[0] = 0x82000000u;
    throws_invalid([&] { const OriginalClassCatalog rejected(invalid); });

    invalid = rows;
    invalid[1].factory_callsite = invalid[0].factory_callsite;
    throws_invalid([&] { const OriginalClassCatalog rejected(invalid); });

    invalid = rows;
    invalid[1].metadata_address = invalid[0].metadata_address;
    throws_invalid([&] { const OriginalClassCatalog rejected(invalid); });

    invalid = rows;
    invalid[1].name = invalid[0].name;
    invalid[1].name_hash = invalid[0].name_hash;
    throws_invalid([&] { const OriginalClassCatalog rejected(invalid); });

    invalid = rows;
    invalid[1].parent_metadata_address = leaf;
    invalid[2].parent_metadata_address = child;
    throws_invalid([&] { const OriginalClassCatalog rejected(invalid); });
}

void rejects_empty_catalog() {
    const std::array<OriginalClassSourceRecord, 0> rows{};
    throws_invalid([&] { const OriginalClassCatalog rejected(rows); });
}
}

int main() {
    generic_source_validated_catalog();
    rejects_empty_catalog();

    // Validate the actual 715-row USA registrar output, not only synthetic rows.
    const OriginalClassCatalog usa(kGeneratedUsaClassRows);
    assert(usa.Count() == 715u);
    assert(usa.Root() != nullptr);
    assert(usa.Root()->source.name == "EStorable");
    assert(usa.FindByName("EStorable") == usa.Root());
    assert(usa.FindByMetadataAddress(usa.Root()->source.metadata_address) == usa.Root());
    assert(usa.FindByName("ENotARealUSAClass") == nullptr);
    return 0;
}
