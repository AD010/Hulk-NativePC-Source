#include "eor_ui_original_dds.h"
#include "eor_native_ui_prompts.h"
#include "native_pc_options_store.h"
#include "eor_archive.h"
#include <algorithm>
#include <stdexcept>
namespace hulk::eor::ui {
OriginalPcUiImage LoadPcMenuArt(
    const std::filesystem::path& index_path,
    const std::filesystem::path& textures_path,std::string_view name) {
  const bool known_prompt=std::any_of(options::kBindingTokens.begin(),
      options::kBindingTokens.end(),[&](std::string_view token) {
        const auto asset=KnownPcPromptAsset(token);
        return !asset.empty() && asset==name;
      });
  if(name!="ui_menubands_da" && name!="ui_menuitems_da" && !known_prompt)
    throw std::invalid_argument("Unrecognized original Hulk PC menu asset");
  auto idx=Index::Load(index_path);
  if(idx.byte_order()!=ByteOrder::Little)
    throw std::invalid_argument("Original PC menu requires a PC LE index");
  const auto rec=idx.FindName("Textures",name);
  if(!rec || !rec->size || rec->size>1u<<20)
    throw std::invalid_argument("Original PC menu resource missing");
  const auto original=ReadResource(textures_path,*rec,1u<<20);
  return DecodePcTxflUi(original,name);
}
} // namespace hulk::eor::ui
