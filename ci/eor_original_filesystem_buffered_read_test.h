#pragma once
#include "eor_original_filesystem_buffered_read.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

inline void TestOriginalBufferedFileRead(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m;std::vector<unsigned char> bytes=std::vector<unsigned char>(0x50000u);std::FILE* file=nullptr;U lock=0,reads=0,locks=0,unlocks=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);} void WriteWord(U a,U v){m[a]=v;}
    U ReadByte(U a){return (ReadWord(a&~3u)>>(24u-8u*(a&3u)))&255u;}
    void WriteByte(U a,U v){auto& w=m[a&~3u];auto sh=24u-8u*(a&3u);w=(w&~(255u<<sh))|((v&255u)<<sh);}
    void CopyOriginalFileStreamBytes(U d,U s,U n){Check(s+n<=bytes.size()&&d+n<=bytes.size()&&n<=65536u);std::copy_n(bytes.begin()+s,n,bytes.begin()+d);}
    void LockOriginalDisposalTicket(U a,U t){Check(!lock&&a==OriginalBufferedReadLock&&t==0xffffffffu);lock=a;++locks;}
    void UnlockOriginalDisposalTicket(U a){Check(lock==a);lock=0u;++unlocks;}
    U CallOriginalFileStreamRead(U h,U d,U n,U out,U over){Check(lock&&h==1u&&d+n<=bytes.size()&&!over);++reads;auto got=std::fread(bytes.data()+d,1,n,file);WriteWord(out,static_cast<U>(got));return std::ferror(file)?0u:1u;}
    U CallOriginalFileStreamSetPointer(U h,U offset,U hi,U origin){Check(h==1u&&!hi&&origin<=2u);if(std::fseek(file,static_cast<long>(offset),origin==0u?SEEK_SET:origin==1u?SEEK_CUR:SEEK_END))return 0xffffffffu;auto pos=std::ftell(file);return pos<0?0xffffffffu:static_cast<U>(pos);}
    U CallOriginalFileStreamErrorName(U,U){std::abort();} U CallOriginalFileStreamErrorCode(){std::abort();} void CallOriginalFileStreamSetError(U){std::abort();} void CallOriginalFileStreamReport(U){std::abort();}
  };
  constexpr U p=0x60000u,b=0x61000u,storage=0x10000u,dst=0x30000u,flag=0x62000u,out=0x62004u;
  for(U mode=0;mode<16u;++mode){
    Ops o;o.file=std::tmpfile();Ops::Check(o.file!=nullptr);const bool shared=mode&1u;const U size=(mode&2u)?65536u:70019u;
    std::vector<unsigned char> payload(size);for(U i=0;i<size;++i)payload[i]=static_cast<unsigned char>((i*13u+(i>>8u))&255u);
    Ops::Check(std::fwrite(payload.data(),1,payload.size(),o.file)==payload.size()&&std::fflush(o.file)==0&&std::fseek(o.file,0,SEEK_SET)==0);
    o.m={{p,0x82073aa0u},{p+792u,1u},{p+796u,(mode&4u)?storage|1u:0x63000u},{0x63000u,storage},{p+800u,0xffffffffu},{p+804u,0u},{p+808u,0u},{p+812u,shared?b:0u},{p+820u,(mode&8u)?4096u:0u},{b,0u},{b+4u,storage},{b+8u,4096u},{b+12u,0u},{b+16u,0u},{b+20u,0u},{b+24u,0u},{0x82ed3628u,0u},{0x82073a94u,0u},{0x82073a98u,1u},{0x82073a9cu,2u}};
    auto seek=[&](U pos){Ops::Check(SeekOriginalBufferedFileStream(p,pos,0u,o)==pos);};
    auto check=[&](U pos,U count,U expected){auto n=ReadOriginalBufferedFileStream<true>(p,dst,count,flag,out,o);Ops::Check(n==expected&&TellOriginalBufferedFileStream(p,o)==pos+n&&!o.lock&&o.locks==o.unlocks&&!o.ReadWord(b+24u));if(n)Ops::Check(std::equal(o.bytes.begin()+dst,o.bytes.begin()+dst+n,payload.begin()+pos));};
    seek(4090u);check(4090u,32u,32u);seek(65530u);check(65530u,32u,std::min(32u,size-65530u));
    seek(size-3u);check(size-3u,12u,3u);seek(size);check(size,10u,0u);seek(size+50u);check(size+50u,4u,0u);
    seek(1u);check(1u,16u,16u);const auto reads=o.reads;check(17u,0u,0u);Ops::Check(o.reads==reads);
    Ops::Check(std::fclose(o.file)==0);
  }
}
