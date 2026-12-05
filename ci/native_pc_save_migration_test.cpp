#include "../native_port/src/native_pc_save_migration.h"
#include <cassert>
#include <chrono>
namespace fs=std::filesystem;
using namespace hulk::save;
int main(){
  auto tmp=fs::temp_directory_path()/("hulk-migration-"+std::to_string(
      std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directory(tmp);
  struct Cleanup {fs::path p;~Cleanup(){std::error_code e;fs::remove_all(p,e);}} cleanup{tmp};
  auto base=tmp/"old", native=tmp/"native";
  auto source=base/"0000000000000001"/"534507F1"/"00000001"/"HULK.SAV"/"HULK.SAV";
  std::vector<uint8_t> data(256,17);
  const auto put_word=[](std::vector<uint8_t>& bytes,size_t at,uint32_t value){
    for(unsigned i=0;i<4;++i)bytes[at+i]=uint8_t(value>>(24-8*i));
  };
  put_word(data,4,245u);
  put_word(data,8,kUsaProgressBuildTag);
  auto crc=NativeMetadataCrc(data.data()+12,data.size()-12);
  for(unsigned i=0;i<4;++i)data[i]=uint8_t(crc>>(24-8*i));
  assert(ValidOriginalUsaProgress(data.data(),data.size()));
  // Header corruption is outside the CRC. Refuse every incompatible
  // envelope without creating a destination slot or migration marker.
  for(const auto& [offset,value]:std::array<std::pair<size_t,uint32_t>,5>{{
      {4,11u},{4,224u},{4,257u},{8,0x14485c10u},{8,0u}}}) {
    auto bad=data;put_word(bad,offset,value);
    assert(ValidLegacyProgress(bad.data(),bad.size()));
    assert(!ValidOriginalUsaProgress(bad.data(),bad.size()));
    auto rejected=tmp/("rejected-"+std::to_string(offset)+"-"+std::to_string(value));
    assert(CommitMetadata(source,bad.data(),bad.size()));
    assert(MigrateLegacyProgressOnce(rejected,{base,{}})==MigrationResult::IoFailure);
    assert(!fs::exists(rejected/"HULK.SAV") && !fs::exists(rejected/"migration-v1.done"));
    assert(migration_detail::Read(source,1024)==bad);
    // An already staged, incompatible slot must not seal migration either.
    const auto staged=rejected/"HULK.SAV"/"HULK.SAV";
    assert(CommitMetadata(staged,bad.data(),bad.size(),false));
    assert(MigrateLegacyProgressOnce(rejected,{base,{}})==MigrationResult::IoFailure);
    assert(!fs::exists(rejected/"migration-v1.done"));
    assert(migration_detail::Read(staged,1024)==bad);
  }
  fs::remove(source);
  assert(CommitMetadata(source,data.data(),data.size(),false));
  assert(MigrateLegacyProgressOnce(native,{base,{}})==MigrationResult::Copied);
  assert(migration_detail::Read(native/"HULK.SAV"/"HULK.SAV",1024)==data);
  assert(migration_detail::Read(source,1024)==data);
  fs::remove_all(native/"HULK.SAV");
  assert(MigrateLegacyProgressOnce(native,{base,{}})==MigrationResult::AlreadyInitialized);
  assert(!fs::exists(native/"HULK.SAV"));
  auto second=base/"0000000000000002"/"534507F1"/"00000001"/"HULK.SAV"/"HULK.SAV";
  data[15]^=1;crc=NativeMetadataCrc(data.data()+12,data.size()-12);
  for(unsigned i=0;i<4;++i)data[i]=uint8_t(crc>>(24-8*i));
  assert(CommitMetadata(second,data.data(),data.size(),false));
  auto conflict=tmp/"conflict";
  assert(MigrateLegacyProgressOnce(conflict,{base,{}})==MigrationResult::Conflict);
  assert(!fs::exists(conflict/"HULK.SAV"));
  assert(!fs::exists(conflict/"migration-v1.done"));
  auto partial=tmp/"partial";
  fs::create_directories(partial/"HULK.SAV");
  assert(MigrateLegacyProgressOnce(partial,{base,{}})==MigrationResult::IoFailure);
  assert(!fs::exists(partial/"migration-v1.done"));
  // Existing payload plus unreadable metadata must not seal migration.
  // Repairing the metadata permits retry without touching the payload.
  auto corrupt=tmp/"corrupt-native";
  auto corrupt_payload=corrupt/"HULK.SAV"/"HULK.SAV";
  auto corrupt_header=corrupt/"Headers"/"HULK.SAV.header";
  assert(CommitMetadata(corrupt_payload,data.data(),data.size(),false));
  assert(CommitMetadata(corrupt_header,"broken",6,false));
  assert(MigrateLegacyProgressOnce(corrupt,{base,{}})==MigrationResult::IoFailure);
  assert(!fs::exists(corrupt/"migration-v1.done"));
  assert(migration_detail::Read(corrupt_payload,1024)==data);
  const auto metadata=EncodeNativeMetadata(u"Hulk");
  assert(metadata && CommitMetadata(corrupt_header,metadata->data(),metadata->size()));
  assert(MigrateLegacyProgressOnce(corrupt,{base,{}})==MigrationResult::AlreadyInitialized);
  assert(migration_detail::Read(corrupt_payload,1024)==data);
  auto existing=tmp/"existing-directory-only";
  assert(CommitMetadata(existing/"HULK.SAV"/"HULK.SAV",data.data(),data.size(),false));
  assert(MigrateLegacyProgressOnce(existing,{base,{}})==MigrationResult::AlreadyInitialized);
  auto wrong_marker=tmp/"wrong-marker";
  constexpr char bad[]="bad";
  assert(CommitMetadata(wrong_marker/"migration-v1.done",bad,sizeof(bad)-1,false));
  assert(MigrateLegacyProgressOnce(wrong_marker,{base,{}})==MigrationResult::IoFailure);
  // A metadata-only legacy slot is not an empty/new-game profile.
  auto incomplete_base=tmp/"incomplete-old";
  auto incomplete_title=incomplete_base/"0000000000000001"/"534507F1";
  auto orphan=incomplete_title/"Headers"/"00000001"/"HULK.SAV.header";
  assert(CommitMetadata(orphan,"header",6,false));
  auto incomplete=tmp/"incomplete-native";
  assert(MigrateLegacyProgressOnce(incomplete,{incomplete_base,{}})==MigrationResult::IoFailure);
  assert(!fs::exists(incomplete/"migration-v1.done"));
  assert(!fs::exists(incomplete/"HULK.SAV"));
  // A subsequent retry must migrate the now-available original data.
  auto late=incomplete_title/"00000001"/"HULK.SAV"/"HULK.SAV";
  assert(CommitMetadata(late,data.data(),data.size(),false));
  assert(MigrateLegacyProgressOnce(incomplete,{incomplete_base,{}})==MigrationResult::Copied);
  assert(migration_detail::Read(incomplete/"HULK.SAV"/"HULK.SAV",1024)==data);
  assert(migration_detail::Read(late,1024)==data);
  auto empty=tmp/"empty";
  assert(MigrateLegacyProgressOnce(empty,{tmp/"missing",{}})==MigrationResult::NewGame);
  assert(MigrateLegacyProgressOnce(empty,{base,{}})==MigrationResult::AlreadyInitialized);
}
