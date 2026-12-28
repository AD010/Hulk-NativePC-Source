#include <algorithm>
#include <atomic>
#include <cassert>
#include <cctype>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#ifdef _WIN32
#include <io.h>
#else
#include <sys/types.h>
#include <unistd.h>
#endif
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
namespace fs=std::filesystem;

// Use the wide Windows CRT entry point so clang-cl does not trip the UCRT
// deprecated-fopen diagnostic under the test's warnings-as-errors policy.
FILE* OpenTestFile(const fs::path& path) {
    FILE* fp = nullptr;
#if defined(_WIN32)
    if (::_wfopen_s(&fp, path.c_str(), L"w+b") != 0) return nullptr;
#else
    const std::string native = path.string();
    fp = std::fopen(native.c_str(), "w+b");
#endif
    return fp;
}
struct NativeSaveStage {
    fs::path host;
    std::string device, link;
    std::atomic<bool> closed{false}, failed{false};
};
std::mutex g_stage_admission,g_links_lock,g_open_lock;
std::shared_ptr<NativeSaveStage> g_native_stage;
std::map<std::string,std::string> g_links;
std::map<std::string,fs::path> g_devices;
constexpr char kNativeSaveDevicePrefix[] = "\\DEVICE\\HULKNATIVESAVE\\";
std::string Upper(std::string s) {
    for (char& c : s) c = char(std::toupper(uint8_t(c)));
    return s;
}
std::string Normalize(std::string p) {
    std::replace(p.begin(), p.end(), '/', '\\');
    std::string out;
    for (char c : p) {
        if (c == '\\' && !out.empty() && out.back() == '\\') continue;
        out += c;
    }
    while (out.size() > 1 && out.back() == '\\') out.pop_back();
    return out;
}
struct File {
    fs::path host;
    FILE* fp=nullptr;
    std::shared_ptr<NativeSaveStage> stage;
    std::mutex io;
};
std::vector<File*> g_open;
#include "methods.inc"
int main(int argc,char** argv) {
    assert(argc==2);
    const fs::path root=argv[1];
    assert(fs::create_directory(root/"stage"));
    auto stage_path=root/"stage";
    auto host=stage_path.string();
    auto payload=stage_path/"HULK.SAV";
    const std::string alias="\\??\\SAVE:", other="\\??\\OTHER:";
    unsigned cases=0;
    for(unsigned n=0;n<64;++n) {
        const auto device=std::string(kNativeSaveDevicePrefix)+std::to_string(n);
        for(unsigned mode=0;mode<8;++mode) {
            assert(!g_native_stage && g_open.empty());
            g_links[other]="\\DEVICE\\OTHER";
            g_devices["\\DEVICE\\OTHER"]=root;
            assert(!MountNativeSaveStage(alias,"\\DEVICE\\BAD",host));
            assert(!MountNativeSaveStage(alias,device,(root/"missing").string()));
            assert(!MountNativeSaveStage(other,device,host));
            assert(MountNativeSaveStage(alias,device,host));
            auto stage=g_native_stage;
            assert(g_links.at(alias)==device && g_devices.at(device)==stage_path);
            assert(!MountNativeSaveStage("\\??\\SECOND:",device,host));
            assert(!CloseNativeSaveStage(alias,device+"BAD",host));
            assert(!CloseNativeSaveStage(alias,device,(root/"bad").string()));
            assert(!stage->closed && g_native_stage==stage);
            File f;f.host=payload;f.stage=stage;
            f.fp=OpenTestFile(payload);assert(f.fp);
            File unrelated;unrelated.host=root/"OTHER";unrelated.fp=OpenTestFile(unrelated.host);assert(unrelated.fp);
            g_open={&f,&unrelated};
            assert(std::fwrite("HULK",1,4,f.fp)==4);
            assert(Seek(f.fp,0));assert(!Seek(f.fp,UINT64_MAX));
            assert(Resize(f,8,true));assert(fs::file_size(payload)==8);
            assert(Resize(f,16,false));assert(fs::file_size(payload)==8);
            assert(Resize(f,3,false));assert(fs::file_size(payload)==3);
            if(mode==1)stage->failed=true;
            if(mode==2)g_links[alias]="\\DEVICE\\OTHER";
            if(mode==3)g_devices[device]=root;
            if(mode==4) {f.host=stage_path/"missing";assert(!Resize(f,4,false));assert(stage->failed);}
            if(mode==5)g_links.erase(alias);
            if(mode==6)g_devices.erase(device);
            if(mode==7) {f.host=stage_path/"missing";assert(!Resize(f,4,true));assert(stage->failed);}
            assert(CloseNativeSaveStage(alias,device,host)==(mode==0));
            assert(stage->closed && !g_native_stage && !f.fp && unrelated.fp);
            assert(!Resize(f,8,true));
            assert(!CloseNativeSaveStage(alias,device,host));
            assert(g_links.at(other)=="\\DEVICE\\OTHER" && g_devices.at("\\DEVICE\\OTHER")==root);
            if(mode==2)assert(g_links.at(alias)=="\\DEVICE\\OTHER");else assert(!g_links.contains(alias));
            if(mode==3)assert(g_devices.at(device)==root);else assert(!g_devices.contains(device));
            assert(std::fclose(unrelated.fp)==0);unrelated.fp=nullptr;g_open.clear();
            g_links.erase(alias);g_devices.erase(device);
            fs::remove(payload);fs::remove(root/"OTHER");++cases;
        }
    }
    std::cout<<cases<<" native stage mount/close/resize scenarios passed\n";
}
