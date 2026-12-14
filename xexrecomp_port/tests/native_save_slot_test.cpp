#include "hulk_6534_save_slot.h"
#include <algorithm>
#include <cassert>
#include <iostream>
using namespace hulk::xex6534::save_slot;
namespace hs = hulk::save;
static void Put(Bytes& b, size_t at, uint32_t v) {
    for (unsigned i = 0; i != 4; ++i) b[at+i] = uint8_t(v >> (24-8*i));
}
static Bytes Save(uint8_t value) {
    Bytes b(96, value);
    Put(b,4,81); Put(b,8,hs::kUsaProgressBuildTag);
    Put(b,0,hs::NativeMetadataCrc(b.data()+12,b.size()-12));
    return b;
}
static void Write(const fs::path& p,const Bytes& b) {
    std::ofstream f(p,std::ios::binary|std::ios::trunc);
    f.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));
    f.close(); assert(f);
}
int main() {
    auto documents = fs::temp_directory_path() / ("hulk-save-qa-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    auto root = hulk::native_save::RootUnderDocuments(documents,hulk::native_save::kHulkTitle,1);
    auto retail = documents / "SEGA" / "The Incredible Hulk" / "HULK.sav";
    fs::create_directories(retail.parent_path());
    const Bytes original{1,2,3,4}; Write(retail,original);
    const auto a=Save(4), b=Save(19), c=Save(73);
    // Startup and enumeration leave no empty NativePC/SavedGames tree.
    assert(!fs::exists(root));
    assert(Layout(root) && !Inspect(root).progress && MountName(root));
    assert(!fs::exists(root));
    assert(hulk::native_save::RootUnderDocuments(documents,0,1).empty());
    assert(hulk::native_save::RootUnderDocuments(documents,hulk::native_save::kHulkTitle,2).empty());
    auto snapshot=Inspect(root); auto stage=MakeStage(root);
    assert(fs::is_directory(root) && fs::is_directory(root/"Headers"));
    Write(stage/"HULK.SAV",a);
    assert(Publish(root,stage,snapshot,u"Mission 1"));
    assert(!fs::exists(stage)); assert(Inspect(root).progress==a && Inspect(root).display==u"Mission 1");
    snapshot=Inspect(root); stage=MakeStage(root); Write(stage/"HULK.SAV",b);
    assert(Publish(root,stage,snapshot,u"Mission 2"));
    assert(Inspect(root).progress==b && Inspect(root).display==u"Mission 2");
    bool found=false;
    for (const auto& entry:fs::directory_iterator(Payload(root).parent_path()))
        if (entry.is_directory() && fs::exists(entry.path()/"previous")) {
            assert(Read(entry.path()/"previous",1024)==a); found=true;
        }
    assert(found);
    for (size_t i=0;i<c.size();++i) {
        auto corrupt=c;corrupt[i]^=0x80;
        if (hs::ValidOriginalUsaProgress(corrupt.data(),corrupt.size())) continue;
        snapshot=Inspect(root);stage=MakeStage(root);Write(stage/"HULK.SAV",corrupt);
        assert(!Publish(root,stage,snapshot,u"Invalid"));
        assert(Inspect(root).progress==b && fs::exists(stage/"HULK.SAV"));
        fs::remove_all(stage);
    }
    snapshot=Inspect(root); stage=MakeStage(root); Write(stage/"HULK.SAV",c);
    Write(Payload(root),a);
    assert(!Publish(root,stage,snapshot,u"Conflict"));
    assert(Inspect(root).progress==a && fs::exists(stage));
    fs::remove_all(stage);
    snapshot=Inspect(root); stage=MakeStage(root); Write(stage/"HULK.SAV",c);
    assert(!Publish(root,stage,snapshot,std::u16string(128,u'x')));
    assert(Inspect(root).progress==a && fs::exists(stage));
    fs::remove_all(stage);
    snapshot=Inspect(root); stage=MakeStage(root); Write(stage/"HULK.SAV",c);
    Write(stage/"unknown.bin",original);
    assert(!Publish(root,stage,snapshot,u"Unknown") && Read(stage/"unknown.bin",1024)==original);
    assert(Inspect(root).progress==a); fs::remove_all(stage);
    auto unrelated=root/"Headers"/"unrelated";fs::create_directory(unrelated);Write(unrelated/"HULK.SAV",c);
    assert(!Publish(root,unrelated,snapshot,u"Wrong stage") && fs::exists(unrelated/"HULK.SAV"));
    auto meta=Inspect(root).metadata;
    fs::remove(Header(root)); assert(Inspect(root).progress==a && !Inspect(root).metadata);
    Bytes legacy(328); legacy[7]=1; legacy[9]='X';
    const std::string leaf="HULK.SAV"; std::copy(leaf.begin(),leaf.end(),legacy.begin()+264);
    Write(Header(root),legacy); assert(Inspect(root).display==u"X");
    auto invalid=legacy; invalid[7]=2; Write(Header(root),invalid);
    bool rejected=false;try { (void)Inspect(root); }catch(...) {rejected=true;} assert(rejected);
    Write(Header(root),*meta);
#ifndef _WIN32
    snapshot=Inspect(root); stage=MakeStage(root); fs::create_symlink(retail,stage/"HULK.SAV");
    assert(!Publish(root,stage,snapshot,u"Link") && fs::exists(stage)); fs::remove_all(stage);
#endif
    assert(Read(retail,1024)==original);
    fs::remove_all(documents);
    std::cout<<"native save create, replacement, previous backup, CRC/length/tag mutations, concurrent snapshot change, metadata and retail isolation PASS\n";
}
