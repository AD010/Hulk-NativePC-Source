#pragma once
#include "ShaderContract.h"
#include "TextureCacheBridge.h"
#include <d3dcompiler.h>
#include <unordered_map>
namespace hulkpc::shadercache {
using CreatePS=HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,const DWORD*,IDirect3DPixelShader9**);
inline std::once_flag config;
inline bool enabled=false,capture=false,compileHlsl=false;
inline bool vertexEnabled=false,vertexCapture=false;
inline std::mutex hlslMutex;
// Empty vector means this identity failed; do not retry every CreateShader.
inline std::unordered_map<std::wstring,std::vector<uint32_t>> hlslResults;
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
    compileHlsl=GetPrivateProfileIntW(L"Graphics",L"EnableExperimentalHlslCompile",0,ini)==1;
    capture=GetPrivateProfileIntW(L"Graphics",L"CaptureOriginalPixelShaders",0,ini)==1;
    vertexEnabled=GetPrivateProfileIntW(L"Graphics",L"EnableExperimentalVertexShaderCache",0,ini)==1;
    vertexCapture=GetPrivateProfileIntW(L"Graphics",L"CaptureOriginalVertexShaders",0,ini)==1;
    if(capture || vertexCapture) {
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

inline bool ReadHlsl(const std::wstring& path,std::vector<char>& data) {
  HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(f==INVALID_HANDLE_VALUE)return false;
  LARGE_INTEGER length{};
  bool ok=GetFileSizeEx(f,&length) && length.QuadPart>0 && length.QuadPart<=2*1024*1024;
  if(ok) {
    try {data.resize(static_cast<size_t>(length.QuadPart));}
    catch(...) {CloseHandle(f);return false;}
    DWORD got=0;
    ok=ReadFile(f,data.data(),static_cast<DWORD>(data.size()),&got,nullptr) && got==data.size();
  }
  CloseHandle(f);
  return ok && !memchr(data.data(),0,data.size());
}
inline bool CompileLocalHlsl(const std::wstring& key,const std::vector<uint32_t>& original,
                            std::vector<uint32_t>& replacement,const char** reason=nullptr) {
  if(reason)*reason=nullptr;
  const auto fail=[&](const char* why){if(reason)*reason=why;return false;};
  std::lock_guard<std::mutex> lock(hlslMutex);
  auto found=hlslResults.find(key);
  if(found!=hlslResults.end()) {
    if(found->second.empty())return fail("cached rejection");
    replacement=found->second;return true;
  }
  auto& cached=hlslResults[key];
  Contract contract;
  if(!Parse(original.data(),original.size(),contract) ||
     (contract.version!=0xffff0200u && contract.version!=0xffff0300u))return fail("original pixel shader token stream");
  std::map<std::string,Binding> bindings;
  if(!ReflectLeaf(contract,bindings))return fail("original CTAB leaf reflection");
  std::vector<char> source;
  if(!ReadHlsl(shaderDir+key+L".hlsl",source))return fail("local HLSL file read");
  // Use Windows' own compiler, never search the game directory for a DLL.
  static HMODULE module=LoadLibraryExW(L"d3dcompiler_47.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
  static auto compiler=module?reinterpret_cast<decltype(&D3DCompile)>(
                              GetProcAddress(module,"D3DCompile")):nullptr;
  if(!compiler)return fail("system D3DCompiler_47 unavailable");
  ID3DBlob* code=nullptr; ID3DBlob* errors=nullptr;
  const char* profile=contract.version==0xffff0200u?"ps_2_0":"ps_3_0";
  HRESULT hr=compiler(source.data(),source.size(),nullptr,nullptr,nullptr,"main",profile,
                      D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
  if(errors)errors->Release();
  if(FAILED(hr) || !code) {
    if(code)code->Release();
    return fail("D3DCompile rejected source/profile");
  }
  std::vector<uint32_t> words;
  const size_t size=code->GetBufferSize();
  if(size>=12 && size<=524288 && size%4==0) {
    try {words.resize(size/4);}
    catch(...) {code->Release();return fail("compiled bytecode allocation");}
    memcpy(words.data(),code->GetBufferPointer(),size);
  }
  code->Release();
  if(!NormalizeCompiled(original,words,cached,reason))return false;
  replacement=cached;return true;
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
  std::wstring key=std::wstring(L"PS_")+digest;
  std::wstring filename=key+L".bin";
  if(capture)Capture(dumpDir+filename,code);
  if(!enabled)return false;
  std::vector<uint32_t> replacement;
  if(!Read(shaderDir+filename,replacement) ||
     !Compatible(code.data(),code.size(),replacement.data(),replacement.size())) {
    if(!compileHlsl || !CompileLocalHlsl(key,code,replacement))return false;
  }
  if(code==replacement || (code[0]!=0xffff0200u && code[0]!=0xffff0300u))return false;
  IDirect3DPixelShader9* candidate=nullptr;
  HRESULT hr=create(dev,reinterpret_cast<const DWORD*>(replacement.data()),&candidate);
  if(FAILED(hr) || !candidate) {
    if(candidate)candidate->Release();
    return false;
  }
  (*output)->Release();*output=candidate;
  return true;
}

// Same-profile vertex cache. Intentionally no automatic SM2 -> SM3
// promotion: the original VS/PS linkage must stay valid. Capture operates
// independently of replacement, including on the original Font shader.
using CreateVS=HRESULT (STDMETHODCALLTYPE*)(IDirect3DDevice9*,const DWORD*,IDirect3DVertexShader9**);
inline bool ReplaceVertex(const wchar_t* ini,IDirect3DDevice9* dev,
                          IDirect3DVertexShader9** output,CreateVS create,
                          bool protectOriginal) {
  Configure(ini);
  if((!vertexEnabled && !vertexCapture) || !dev || !output || !*output || !create)return false;
  UINT size=0;
  if(FAILED((*output)->GetFunction(nullptr,&size)) || size<12 || size>524288 || size%4)return false;
  std::vector<uint32_t> original(size/4);
  UINT actual=size;
  if(FAILED((*output)->GetFunction(original.data(),&actual)) || actual!=size)return false;
  if(original[0]!=0xfffe0200u && original[0]!=0xfffe0300u)return false;
  wchar_t digest[65]{};
  if(!texturecache::Digest(original.data(),size,digest))return false;
  const std::wstring filename=std::wstring(L"VS_")+digest+L".bin";
  if(vertexCapture)Capture(dumpDir+filename,original);
  // Scoped Font and scene projection corrections rely on original shader
  // behavior. Matching CTAB/register layout alone does not prove that
  // replacement bytecode retains that behavior. Capture remains independent.
  if(!vertexEnabled || protectOriginal)return false;
  std::vector<uint32_t> replacement;
  if(!Read(shaderDir+filename,replacement) || replacement==original ||
     !Compatible(original.data(),original.size(),replacement.data(),replacement.size()))return false;
  IDirect3DVertexShader9* candidate=nullptr;
  const HRESULT hr=create(dev,reinterpret_cast<const DWORD*>(replacement.data()),&candidate);
  if(FAILED(hr) || !candidate) {
    if(candidate)candidate->Release();
    return false;
  }
  (*output)->Release();*output=candidate;
  return true;
}
}
