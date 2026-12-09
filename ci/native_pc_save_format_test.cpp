#include "../native_port/src/native_pc_save_format.h"
#include "native_pc_original_save_header_test.h"
#include "native_pc_save_writer_test.h"
#include "native_pc_save_fields_test.h"
#include "native_pc_save_event_bits_test.h"
#include "native_pc_save_mission_records_test.h"
#include "eor_crc32_test.h"
#include "eor_normalized_name_crc_test.h"
#include "eor_game_settings_test.h"
#include "eor_native_save_crc_route_test.h"
#include "../native_port/src/native_pc_save_known_tables.h"
#include "../native_port/src/native_pc_save_recovery.h"
#include <cstdlib>
#include <cassert>
#include <stdexcept>
#include <vector>
using namespace hulk::save::format;
namespace {
void Put(std::vector<std::byte>& b,size_t p,uint32_t word,bool big) {
  for(unsigned i=0;i<4;++i)
    b[p+i]=std::byte((word>>(8*(big?3-i:i)))&255);
}
uint32_t Crc(const std::vector<std::byte>& b) {
  uint32_t crc=0xffffffffu;
  for(size_t p=12;p<b.size();++p) {
    crc^=std::to_integer<uint8_t>(b[p]);
    for(unsigned i=0;i<8;++i)
      crc=(crc>>1)^((crc&1u)?0xedb88320u:0);
  }
  return crc^0xffffffffu;
}
}
int main(int argc,char** argv) {
  TestOriginalSaveHeader();
  TestRetailPcSaveWriter();
  TestNativePcSaveFields();
  TestNativePcSaveEventBits();
  TestNativePcSaveMissionRecords();
  TestOriginalBufferCrc32();
  TestOriginalNormalizedNameCrc();
  TestOriginalGameSettingsBlock();
  TestNativeSaveCrcRoute();
  // Exercise the actual native host flush on disk, not a mocked success.
  // The USA reader validates the padded extent, build tag and payload CRC.
  {
    const auto root=std::filesystem::temp_directory_path() /
        ("hulk-flush-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directory(root);
    const auto payload=root/"HULK.SAV";
    const auto check=[](bool b){if(!b)std::abort();};
    const auto write=[&](const std::vector<std::byte>& data) {
      std::ofstream f(payload,std::ios::binary|std::ios::trunc);
      f.write(reinterpret_cast<const char*>(data.data()),static_cast<std::streamsize>(data.size()));
      f.close();check(bool(f));
    };
    check(FlushOriginalUsaProgress(payload)==NativeUsaFlushResult::Missing);
    check(FlushOriginalUsaProgress(root/"absent"/"HULK.SAV")==NativeUsaFlushResult::IoFailure);
    for(size_t size:{64u,96u,256u,1024u}) {
      std::vector<std::byte> valid(size,std::byte{0x42});
      Put(valid,4,static_cast<uint32_t>(size-7u),true);
      Put(valid,8,kOriginalUsaSaveTag,true);
      Put(valid,0,Crc(valid),true);
      write(valid);
      check(FlushOriginalUsaProgress(payload)==NativeUsaFlushResult::Durable);
      for(size_t i=0;i<size;++i) {
        auto changed=valid;changed[i]^=std::byte{0x80};
        const auto expected=hulk::save::ValidOriginalUsaProgress(
            reinterpret_cast<const uint8_t*>(changed.data()),changed.size());
        write(changed);
        check(FlushOriginalUsaProgress(payload)==(expected?NativeUsaFlushResult::Durable:NativeUsaFlushResult::Invalid));
        std::ifstream in(payload,std::ios::binary);
        std::vector<std::byte> reread(changed.size());
        check(bool(in.read(reinterpret_cast<char*>(reread.data()),static_cast<std::streamsize>(reread.size()))) &&
              in.peek()==std::char_traits<char>::eof() && reread==changed);
      }
      valid.pop_back();write(valid);
      check(FlushOriginalUsaProgress(payload)==NativeUsaFlushResult::Invalid);
    }
    write({});check(FlushOriginalUsaProgress(payload)==NativeUsaFlushResult::Invalid);
    std::filesystem::remove(payload);
    std::filesystem::create_directory(payload);
    check(FlushOriginalUsaProgress(payload)==NativeUsaFlushResult::Invalid);
    std::filesystem::remove(payload);
#ifndef _WIN32
    const auto other=root/"other";
    std::ofstream(other).put('X');
    std::filesystem::create_symlink(other,payload);
    check(FlushOriginalUsaProgress(payload)==NativeUsaFlushResult::Invalid);
    const auto alias=root/"alias";
    std::filesystem::create_directory_symlink(root,alias);
    check(FlushOriginalUsaProgress(alias/"other")==NativeUsaFlushResult::IoFailure);
#endif
    std::filesystem::remove_all(root);
  }
  // Test rejection even when CI has no private saves.
  for(size_t n:{0u,8u,24u,4096u}) {
    std::vector<std::byte> invalid(n);
    bool rejected=false;
    try{(void)DecodeNativeProgress(invalid);}
    catch(const std::invalid_argument&){rejected=true;}
    if(!rejected)std::abort();
  }
  // Exercise create-only publication even on public CI without private saves.
  {
    const auto path=std::filesystem::temp_directory_path() /
        ("hulk-recovery-test-"+std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    if(!hulk::save::CommitMetadata(path,"old",3,false))std::abort();
    if(hulk::save::CommitMetadata(path,"new",3,false))std::abort();
    std::ifstream input(path,std::ios::binary);
    const std::string actual((std::istreambuf_iterator<char>(input)),{});
    if(actual!="old")std::abort();
    input.close();
    // Simulate a competing creator after the initial absent-target check.
    auto staged=path;staged+=".staged";
    if(!hulk::save::CommitMetadata(staged,"new",3,false))std::abort();
    if(hulk::save::PublishPreparedCommitFile(staged,path,false))std::abort();
    if(!std::filesystem::is_regular_file(staged))std::abort();
    std::ifstream unchanged(path,std::ios::binary);
    const std::string still_old((std::istreambuf_iterator<char>(unchanged)),{});
    unchanged.close();
    if(still_old!="old")std::abort();
    if(!hulk::save::PublishPreparedCommitFile(staged,path,true))std::abort();
    std::ifstream replacement(path,std::ios::binary);
    const std::string now_new((std::istreambuf_iterator<char>(replacement)),{});
    replacement.close();
    if(now_new!="new")std::abort();
    std::filesystem::remove(path);
  }
  // Optional private owner samples, never required or published by CI.
  if(argc==4) TestNativePcSaveFieldCapture(argv[3]);
  if(argc==3 || argc==4) {
    for(int i=1;i<=2;++i) {
      const auto kind=i==1?Kind::XboxBigEndian:Kind::RetailPcLittleEndian;
      const auto result=Read(argv[i],kind);
      assert(result.verified_table_count==5&&result.verified_field_count==853);
      assert(!result.pc_payload_conversion_ready);
      std::ifstream input(argv[i],std::ios::binary|std::ios::ate);
      if(!input)std::abort();
      const auto length=input.tellg();
      if(length<=0||static_cast<uint64_t>(length)>known_detail::maximum)std::abort();
      std::vector<std::byte> source(static_cast<size_t>(length));
      input.seekg(0);
      if(!input.read(reinterpret_cast<char*>(source.data()),static_cast<std::streamsize>(length)))std::abort();
      auto settings_data=DecodeKnownTables(source,kind);
      const auto settings=ReadOriginalGameSettings(settings_data);
      if(!settings || result.original_game_settings!=settings)std::abort();
      if(!UpdateOriginalGameSettings(settings_data,*settings) ||
         EncodeKnownTables(settings_data)!=source)std::abort();
      auto changed=*settings;
      changed.music_gain=0.125f;changed.sfx_gain=0.25f;changed.dialog_gain=0.5f;
      if(!UpdateOriginalGameSettings(settings_data,changed))std::abort();
      const auto edited=EncodeKnownTables(settings_data);
      const auto decoded=DecodeKnownTables(edited,kind);
      if(ReadOriginalGameSettings(decoded)!=changed)std::abort();
      if(decoded.tables!=settings_data.tables)std::abort();
      const auto start=(kind==Kind::XboxBigEndian?20u:16u)+242u*8u+1u+280u*8u;
      if(edited.size()!=source.size())std::abort();
      for(size_t p=4;p<source.size();++p)
        if((p<start+24u||p>=start+36u)&&source[p]!=edited[p])std::abort();
      const auto native=EncodeNativeProgress(DecodeKnownTables(source,kind));
      if(EncodeKnownTables(DecodeNativeProgress(native))!=source)std::abort();
      const auto dir=std::filesystem::temp_directory_path() /
          ("hulk-recovery-sample-"+std::to_string(
              std::chrono::steady_clock::now().time_since_epoch().count()));
      const auto mirror=dir/"progress.hpr", recovered=dir/"recovered.sav";
      if(!StoreNativeProgress(mirror,DecodeKnownTables(source,kind)))std::abort();
      const auto other=kind==Kind::XboxBigEndian?Kind::RetailPcLittleEndian:Kind::XboxBigEndian;
      if(RestoreMissingOriginalProgress(mirror,recovered,other)!=NativeRestoreResult::Unsupported ||
         std::filesystem::exists(recovered))std::abort();
      if(RestoreMissingOriginalProgress(mirror,recovered,kind)!=NativeRestoreResult::Restored ||
         RestoreMissingOriginalProgress(mirror,recovered,kind)!=NativeRestoreResult::Existing)std::abort();
      std::ifstream restored(recovered,std::ios::binary);
      std::vector<std::byte> roundtrip(source.size());
      if(!restored.read(reinterpret_cast<char*>(roundtrip.data()),static_cast<std::streamsize>(roundtrip.size())) ||
         restored.peek()!=std::char_traits<char>::eof() || roundtrip!=source)std::abort();
      restored.close();
      // Windows slot recovery is fully host-owned. Require native metadata
      // and the original Xbox origin even when the file does not exist.
      const auto root=dir/"NativePC"/"SavedGames";
      const auto headers=root/"Headers",slot=root/"HULK.SAV";
      const auto header=headers/"HULK.SAV.header",slot_mirror=headers/"HULK.SAV.hpr";
      const auto payload=slot/"HULK.SAV";
      if(!StoreNativeProgress(slot_mirror,DecodeKnownTables(source,kind)))std::abort();
      if(RecoverNativeXboxSlot(root)!=NativeRestoreResult::IoFailure ||
         std::filesystem::exists(payload))std::abort();
      const auto metadata=hulk::save::EncodeNativeMetadata(u"Hulk");
      if(!metadata)std::abort();
      auto broken=*metadata;broken[0]^=1u;
      if(!hulk::save::CommitMetadata(header,broken.data(),broken.size()) ||
         RecoverNativeXboxSlot(root)!=NativeRestoreResult::Unsupported ||
         std::filesystem::exists(payload))std::abort();
      if(!hulk::save::CommitMetadata(header,metadata->data(),metadata->size()))std::abort();
      const auto outcome=RecoverNativeXboxSlot(root);
      if(kind==Kind::XboxBigEndian){
        if(outcome!=NativeRestoreResult::Restored ||
           RecoverNativeXboxSlot(root)!=NativeRestoreResult::Existing)std::abort();
        std::ifstream recovered_slot(payload,std::ios::binary);
        std::vector<std::byte> restored_bytes(source.size());
        if(!recovered_slot.read(reinterpret_cast<char*>(restored_bytes.data()),
                                static_cast<std::streamsize>(restored_bytes.size())) ||
           recovered_slot.peek()!=std::char_traits<char>::eof() || restored_bytes!=source)std::abort();
      }else if(outcome!=NativeRestoreResult::Unsupported ||
                std::filesystem::exists(payload))std::abort();
      std::filesystem::remove_all(dir);
      for(size_t j=0;j<native.size();j+=97){
        auto bad=native;bad[j]^=std::byte{1};
        bool rejected=false;
        try{(void)DecodeNativeProgress(bad);}
        catch(const std::invalid_argument&){rejected=true;}
        if(!rejected)std::abort();
      }
    }
  } else assert(argc==1);
  for(bool big:{false,true}) {
    std::vector<std::byte> b(512);
    Put(b,4,480,big);
    const size_t start=big?20:16;
    for(unsigned i=0;i<25;++i) {
      Put(b,start+8*i,100+i*100,big);
      Put(b,start+8*i+4,i+1,big);
    }
    Put(b,0,Crc(b),big);
    const auto kind=big?Kind::XboxBigEndian:Kind::RetailPcLittleEndian;
    const auto report=Inspect(b,kind);
    assert(report.sorted_field_count==25 && !report.pc_payload_conversion_ready);
    const auto envelope=DecodeEnvelope(b,kind);
    assert(envelope.fields.size()==25 && envelope.fields.front().id==100 &&
           envelope.fields.back().raw_value==25);
    assert(EncodeEnvelope(envelope)==b);
    bool unknown_schema=false;
    try{(void)DecodeKnownTables(b,kind);}
    catch(const std::invalid_argument&){unknown_schema=true;}
    assert(unknown_schema);
    auto invalid=envelope;
    invalid.fields[2].id=invalid.fields[1].id;
    bool invalid_rejected=false;
    try{(void)EncodeEnvelope(invalid);}
    catch(const std::invalid_argument&){invalid_rejected=true;}
    assert(invalid_rejected);
    b[80]=std::byte{0x8a};
    bool rejected=false;
    try{(void)Inspect(b,kind);}
    catch(const std::invalid_argument&){rejected=true;}
    assert(rejected);
  }
  // Increasing words in file padding cannot extend the declared table.
  for(bool big:{false,true}) {
    const auto kind=big?Kind::XboxBigEndian:Kind::RetailPcLittleEndian;
    const size_t start=big?20u:16u;
    std::vector<std::byte> padded(512);
    for(unsigned i=0;i<25;++i) {
      Put(padded,start+8*i,100+i*100,big);
      Put(padded,start+8*i+4,i+1,big);
    }
    Put(padded,4,static_cast<uint32_t>(start+16u*8u),big);
    Put(padded,0,Crc(padded),big);
    assert(Inspect(padded,kind).sorted_field_count==16u);
    assert(EncodeEnvelope(DecodeEnvelope(padded,kind))==padded);
    bool invalid_kind=false;
    try{(void)Inspect(padded,static_cast<Kind>(9));}
    catch(const std::invalid_argument&){invalid_kind=true;}
    assert(invalid_kind);
    Put(padded,4,static_cast<uint32_t>(start+15u*8u),big);
    Put(padded,0,Crc(padded),big);
    bool truncated=false;
    try{(void)Inspect(padded,kind);}
    catch(const std::invalid_argument&){truncated=true;}
    assert(truncated);
  }
  // Both observed formats share 242 leading IDs but not the value data.
  // The same-platform codec must preserve unknown headers and tail bytes.
  for(bool big:{false,true}) {
    std::vector<std::byte> b(4096);
    const size_t start=big?20u:16u;
    Put(b,4,4000,big);
    Put(b,8,0x12345678u,big);
    for(unsigned i=0;i<242;++i) {
      Put(b,start+8*i,10u+i*10u,big);
      Put(b,start+8*i+4,0xff000000u+i,big);
    }
    for(size_t i=start+242u*8u+4u;i<b.size();++i)
      b[i]=std::byte(i&255u);
    Put(b,0,Crc(b),big);
    const auto kind=big?Kind::XboxBigEndian:Kind::RetailPcLittleEndian;
    const auto envelope=DecodeEnvelope(b,kind);
    assert(envelope.fields.size()==242);
    assert(envelope.fields.back().raw_value==0xff0000f1u);
    assert(EncodeEnvelope(envelope)==b);
    bool unknown_schema=false;
    try{(void)DecodeKnownTables(b,kind);}
    catch(const std::invalid_argument&){unknown_schema=true;}
    assert(unknown_schema);
  }
}
