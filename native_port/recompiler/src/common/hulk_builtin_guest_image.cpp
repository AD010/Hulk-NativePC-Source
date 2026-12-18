#include "hulk_builtin_guest_image.h"
#include "hulk_guest_image_format.h"
#include <windows.h>
#include <cstdint>
#include <string>
extern const char kImageSha1[];
namespace hulk::xexrecomp {
bool LoadBuiltinGuestImage(xex::Image& image,std::string& error) noexcept {
  HMODULE module=GetModuleHandleW(nullptr);
  if(!module) {error="cannot locate the NativePC executable module";return false;}
  const HRSRC resource=FindResourceExW(
      module,L"HULK_PC_GUEST_IMAGE",MAKEINTRESOURCEW(kBuiltinImageResourceId),
      MAKELANGID(LANG_NEUTRAL,SUBLANG_NEUTRAL));
  if(!resource) {
    const DWORD code=GetLastError();
    error="authenticated USA image resource HULK_PC_GUEST_IMAGE/101 is absent from the executable (Win32 "+
          std::to_string(code)+")";
    return false;
  }
  const DWORD size=SizeofResource(module,resource);
  if(!size||size>(768u<<20)) {error="embedded USA image resource has an invalid size";return false;}
  const HGLOBAL loaded=LoadResource(module,resource);
  if(!loaded) {error="Windows could not map the embedded USA image resource";return false;}
  const auto* bytes=static_cast<const uint8_t*>(LockResource(loaded));
  if(!bytes) {error="Windows returned no embedded USA image bytes";return false;}
  return DecodeBuiltinGuestImage(bytes,size,std::string_view(kImageSha1),image,error);
}
}
