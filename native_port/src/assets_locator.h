#pragma once
#include <filesystem>
#include <optional>
#include <functional>
#include <string_view>

namespace hulk::assets {
// True only when the INDEX.IND bytes match the separately audited USA
// global disc index. Big-endian Xbox format alone NEVER proves USA identity.
// On non-Windows builds, without a portable verified hash backend, fail closed.
bool IsPinnedUsaIndex(const std::filesystem::path& original_index) noexcept;


// The actual native locator owns path discovery, hashing, picker and atomic
// TOML write. The current executable loader supplies these two callbacks
// until its live settings and logging owner are replaced. No SDK types.
struct AssetDiscoveryServices {
  std::function<bool(std::string_view,std::string_view)> set_option;
  std::function<void(bool,std::string_view)> report; // true = warning
  // Optional final acceptance check for callers that require a complete
  // resource family (for example, EoR's original MODELS/TEXTURES archives).
  // The common locator still owns USA INDEX.IND identity and TOML persistence.
  std::function<bool(const std::filesystem::path&)> validate_data_root;
};
// This launch path still validates the original module while the native
// graphics resource loader can select an authenticated data-only directory.
std::optional<std::filesystem::path> LocateOrSelectGameData(
    const std::filesystem::path& configured_dir,
    const std::filesystem::path& preferred,
    const std::filesystem::path& config_toml,
    const AssetDiscoveryServices& services);
}  // namespace hulk::assets
