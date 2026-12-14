#include "hulk_6534_save_slot.h"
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
static bool HasDirectory(const fs::path& root) {
    for(const auto& entry:fs::directory_iterator(root))
        if(entry.is_directory())return true;
    return false;
}
int main() {
    auto documents=fs::temp_directory_path()/
        ("hulk-save-flat-qa-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    auto root=hulk::native_save::FlatRootUnderDocuments(
        documents,hulk::native_save::kHulkTitle,hulk::native_save::kSavedGame);
    fs::create_directories(root);
    const auto retail=root/"HULK.sav";
    const Bytes original{1,2,3,4};
    Write(retail,original);
    const auto a=Save(4),b=Save(19),c=Save(73);

    auto snapshot=Inspect(root);
    assert(!snapshot.progress && snapshot.leaf=="HULK_NATIVE.SAV");
    assert(!HasDirectory(root));
    auto stage=MakeStage(root);
    Write(stage/"HULK.SAV",a);
    assert(Publish(root,stage,snapshot,u"Mission 1"));
    assert(!fs::exists(stage));
    assert(Inspect(root).progress==a);
    assert(Read(retail,1024)==original && !HasDirectory(root));

    snapshot=Inspect(root);stage=MakeStage(root);Write(stage/"HULK.SAV",b);
    assert(Publish(root,stage,snapshot,u"Mission 2"));
    assert(Inspect(root).progress==b);
    assert(Read(root/"HULK_NATIVE.SAV.bak",1024)==a);
    assert(!HasDirectory(root));

    for(size_t i=0;i<c.size();++i) {
        auto corrupt=c;corrupt[i]^=0x80;
        if(hs::ValidOriginalUsaProgress(corrupt.data(),corrupt.size()))continue;
        snapshot=Inspect(root);stage=MakeStage(root);Write(stage/"HULK.SAV",corrupt);
        assert(!Publish(root,stage,snapshot,u"Invalid"));
        assert(Inspect(root).progress==b && fs::exists(stage/"HULK.SAV"));
        fs::remove_all(stage);
    }
    snapshot=Inspect(root);stage=MakeStage(root);Write(stage/"HULK.SAV",c);
    Write(Payload(root),a);
    assert(!Publish(root,stage,snapshot,u"Conflict"));
    assert(Inspect(root).progress==a && fs::exists(stage));
    fs::remove_all(stage);

    snapshot=Inspect(root);stage=MakeStage(root);Write(stage/"HULK.SAV",c);
    Write(stage/"unknown.bin",original);
    assert(!Publish(root,stage,snapshot,u"Unknown"));
    assert(Inspect(root).progress==a && fs::exists(stage/"unknown.bin"));
    fs::remove_all(stage);
#ifndef _WIN32
    snapshot=Inspect(root);stage=MakeStage(root);fs::create_symlink(retail,stage/"HULK.SAV");
    assert(!Publish(root,stage,snapshot,u"Link") && fs::exists(stage));
    fs::remove_all(stage);
#endif

    // Copy the prior nested native save into the flat PC Documents folder.
    // It is removed only after byte-for-byte verification and only if there
    // are no unrecognized recovery files or transaction directories.
    auto docs2=fs::temp_directory_path()/
        ("hulk-save-migration-qa-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    auto flat2=hulk::native_save::FlatRootUnderDocuments(
        docs2,hulk::native_save::kHulkTitle,hulk::native_save::kSavedGame);
    auto oldRoot=flat2/"NativePC"/"SavedGames";
    auto oldPayload=oldRoot/"HULK.SAV"/"HULK.SAV";
    fs::create_directories(oldPayload.parent_path());
    const auto legacy=Save(91);Write(oldPayload,legacy);
    const auto migrated=Inspect(flat2);
    assert(migrated.progress==legacy && migrated.leaf=="HULK.SAV");
    assert(!fs::exists(oldRoot) && !fs::exists(flat2/"NativePC"));
    assert(!HasDirectory(flat2));
    fs::remove_all(documents);
    fs::remove_all(docs2);
    std::cout<<"flat Documents save, retail HULK.sav isolation, sibling backup and prior nested-save migration PASS\n";
}
