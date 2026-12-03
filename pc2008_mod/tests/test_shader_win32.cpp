// Real Windows compiler test of the same runtime HLSL path used by HulkPC.asi.
// Original test shaders are synthetic; no game resources or GPU are required.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "PixelShaderCache.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <cstring>

namespace sc=hulkpc::shadercache;
namespace fs=std::filesystem;
struct Cleanup {
    fs::path path;
    ~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}
};
static bool baseline(decltype(&D3DCompile) compile,const char* profile,
                     std::vector<uint32_t>& out) {
    const char* source="float4 Tint : register(c3); float4 main(float4 v : COLOR0) : COLOR0 { return v * Tint; }";
    ID3DBlob* code=nullptr;ID3DBlob* errors=nullptr;
    auto hr=compile(source,std::strlen(source),nullptr,nullptr,nullptr,"main",profile,
                    D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
    if(errors)errors->Release();
    if(FAILED(hr)||!code){if(code)code->Release();return false;}
    const size_t n=code->GetBufferSize();
    if(!n||n%4||n>524288){code->Release();return false;}
    out.resize(n/4);
    std::memcpy(out.data(),code->GetBufferPointer(),n);code->Release();return true;
}
int main() {
    wchar_t root[MAX_PATH]{},unique[MAX_PATH]{};
    const DWORD n=GetTempPathW(MAX_PATH,root);
    if(!n||n>=MAX_PATH||!GetTempFileNameW(root,L"hpc",0,unique))return 1;
    if(!DeleteFileW(unique)||!CreateDirectoryW(unique,nullptr))return 2;
    Cleanup cleanup{unique};
    sc::shaderDir=cleanup.path.wstring()+L"\\";
    auto module=LoadLibraryExW(L"d3dcompiler_47.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!module)return 3;
    auto compile=reinterpret_cast<decltype(&D3DCompile)>(GetProcAddress(module,"D3DCompile"));
    if(!compile)return 4;
    for(const char* profile:{"ps_2_0","ps_3_0"}) {
        const std::wstring key=profile[3]=='2'?L"test_ps2":L"test_ps3";
        std::vector<uint32_t> original,replacement,again;
        if(!baseline(compile,profile,original))return 5;
        {
            std::ofstream file(cleanup.path/(key+L".hlsl"),std::ios::binary);
            file<<"float4 Tint : register(c3); float4 main(float4 v : COLOR0) : COLOR0 { return v * Tint * 0.5; }";
            if(!file)return 6;
        }
        const char* reason=nullptr;
        if(!sc::CompileLocalHlsl(key,original,replacement,&reason)) {
            std::cerr<<"Runtime compiler/ABI normalization failed: "<<profile
                     <<" stage="<<(reason?reason:"unknown")<<"\n";return 7;
        }
        if(original==replacement||!sc::Compatible(original.data(),original.size(),replacement.data(),replacement.size()))return 8;
        if(!fs::remove(cleanup.path/(key+L".hlsl")))return 9;
        if(!sc::CompileLocalHlsl(key,original,again)||again!=replacement)return 10;
        const auto bad=key+L"_bad";
        {
            std::ofstream file(cleanup.path/(bad+L".hlsl"),std::ios::binary);
            file<<"float4 Tint : register(c4); float4 main(float4 v : COLOR0) : COLOR0 { return v * Tint; }";
            if(!file)return 11;
        }
        if(sc::CompileLocalHlsl(bad,original,again))return 12;
        if(sc::CompileLocalHlsl(key+L"_missing",original,again))return 13;
        std::cout<<profile<<": native compiler, original CTAB/DCL and cache passed\n";
    }
    FreeLibrary(module);
    return 0;
}
