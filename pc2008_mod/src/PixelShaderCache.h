#pragma once
#include "ShaderContract.h"
#include "TextureCacheBridge.h"
namespace hulkpc::shadercache {
using CreatePS=HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,const DWORD*,IDirect3DPixelShader9**);
inline std::once_flag config;
inline bool enabled=false,capture=false;
inline std::wstring shaderDir,dumpDir;
inline void Configure(const wchar_t* ini) {
  std::call_once(config,[&]{
    if(!ini || !*ini)return;
    std::wstring path(ini);auto p=path.find_last_of(L"\\/");
    if(p==std::wstring::npos)return;
    auto root=path.substr(0,p+1)+L"HulkBridge\\";
    shaderDir=root+L"shaders\\";
    dumpDir=root+L"local_shader_dump\\";
    enabled=GetPrivateProfileIntW(L"Graphics",L"EnableExperimentalPixelShaderCache",0,ini)==1;
    capture=GetPrivateProfileIntW(L"Graphics",L"CaptureOriginalPixelShaders",0,ini)==1;
    if(capture) {
      CreateDirectoryW(root.c_str(),nullptr);
      CreateDirectoryW(dumpDir.c_str(),nullptr);
    }
  });
}
inline bool Read(const std::wstring& path,std::vector<uint32_t>& code) {
  HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(f==INVALID_HANDLE_VALUE)return false;
  LARGE_INTEGER n{};bool ok=GetFileSizeEx(f,&n) && n.QuadPart>=12 &&
     n.QuadPart<=524288 && !(n.QuadPart%4);
  if(ok) {
    try {code.resize(static_cast<size_t>(n.QuadPart)/4);}
    catch(...) {CloseHandle(f);return false;}
    DWORD read=0;ok=ReadFile(f,code.data(),static_cast<DWORD>(n.QuadPart),&read,nullptr) &&
      read==static_cast<DWORD>(n.QuadPart);
  }
  CloseHandle(f);return ok;
}
inline void Capture(const std::wstring& path,const std::vector<uint32_t>& code) {
  HANDLE f=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(f==INVALID_HANDLE_VALUE)return;
  DWORD size=static_cast<DWORD>(code.size()*4),written=0;
  bool ok=WriteFile(f,code.data(),size,&written,nullptr) && written==size;
  CloseHandle(f);if(!ok)DeleteFileW(path.c_str());
}
inline bool Replace(const wchar_t* ini,IDirect3DDevice9* dev,IDirect3DPixelShader9** output,CreatePS create) {
  Configure(ini);
  if((!enabled && !capture) || !dev || !output || !*output || !create)return false;
  UINT size=0;
  if(FAILED((*output)->GetFunction(nullptr,&size)) || size<12 || size>524288 || size%4)return false;
  std::vector<uint32_t> code(size/4);
  UINT actual=size;
  if(FAILED((*output)->GetFunction(code.data(),&actual)) || actual!=size)return false;
  wchar_t digest[65]{};
  if(!texturecache::Digest(code.data(),size,digest))return false;
  std::wstring filename=std::wstring(L"PS_")+digest+L".bin";
  if(capture)Capture(dumpDir+filename,code);
  if(!enabled)return false;
  std::vector<uint32_t> replacement;
  if(!Read(shaderDir+filename,replacement) ||
     !Compatible(code.data(),code.size(),replacement.data(),replacement.size()) ||
     code==replacement)return false;
  IDirect3DPixelShader9* candidate=nullptr;
  HRESULT hr=create(dev,reinterpret_cast<const DWORD*>(replacement.data()),&candidate);
  if(FAILED(hr) || !candidate) {
    if(candidate)candidate->Release();
    return false;
  }
  (*output)->Release();*output=candidate;
  return true;
}
}
