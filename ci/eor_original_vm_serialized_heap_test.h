#pragma once
#include "eor_original_vm_serialized_heap.h"
#include "eor_original_owner_registry_pool_test.h"
#include "eor_original_vm_instance_constructor_test.h"
#include <algorithm>
#include <cstdlib>
#include <map>
#include <vector>
#include <atomic>
#include <thread>
#include <array>

inline void TestOriginalVmSerializedHeap(){
  using namespace hulk::eor::source_fields;
  using U=std::uint32_t;
  struct Ops{
    std::vector<unsigned char> bytes=std::vector<unsigned char>(0x400000u);
    std::map<U,U> globals;
    U lock44=0,lock72=0,small=0,foreign=0;
    OriginalVmSerializedHeapLocks locks;
    static void Check(bool b){if(!b)std::abort();}
    U ReadByte(U a){if(a>=0x82000000u)return globals.at(a);Check(a>=0x1000u&&a<bytes.size());return bytes[a];}
    U ReadHalf(U a){return (ReadByte(a)<<8)|ReadByte(a+1u);}
    U ReadWord(U a){return (ReadHalf(a)<<16)|ReadHalf(a+2u);}
    void WriteByte(U a,U v){if(a>=0x82000000u){globals.at(a)=v&255u;return;}Check(a>=0x1000u&&a<bytes.size());bytes[a]=static_cast<unsigned char>(v);}
    void WriteHalf(U a,U v){WriteByte(a,v>>8);WriteByte(a+1u,v);}
    void WriteWord(U a,U v){WriteHalf(a,v>>16);WriteHalf(a+2u,v);}
    void ZeroVmHeapBytes(U a,U n){Check(a>=0x1000u&&a<=bytes.size()&&n<=bytes.size()-a);std::fill_n(bytes.begin()+a,n,0u);}
    void MoveVmArenaBytes(U d,U s,U n){std::vector<U> copy;for(U i=0;i<n;++i)copy.push_back(ReadByte(s+i));for(U i=0;i<n;++i)WriteByte(d+i,copy[i]);}
    U VmFormatErrnoAddress(){return 0x3400u;}
    void VmFormatInvalidParameter(){std::abort();}
    void MoveVmFormatBytes(U d,U s,U n){MoveVmArenaBytes(d,s,n);}
    void FillVmFormatBytes(U d,U v,U n){for(U i=0;i<n;++i)WriteByte(d+i,v);}
    void CopyVmFormatSpecial(U d,U n,U s){Check(n==22u);for(U i=0;i<n;++i){const auto c=ReadByte(s+i);WriteByte(d+i,c);if(!c)return;}std::abort();}
    U ResolveVmPoolManager(){return 0x2000u;}
    void LockVmHeap(U a,U t){locks.LockVmHeap(a,t);if(a==0x20f4u){Check(t==0u||t==0xffffffffu);++small;}else if(a==0x102cu){Check(!lock44&&(t==0xffffffffu||(t==0u&&lock72)));++lock44;}else{Check(a==0x1048u&&!lock72&&t==0xffffffffu);++lock72;}}
    void UnlockVmHeap(U a){if(a==0x20f4u){Check(small>0u);--small;}else if(a==0x102cu){Check(lock44==1u);--lock44;}else{Check(a==0x1048u&&lock72==1u);--lock72;}locks.UnlockVmHeap(a);}
    void ReleaseVmDescriptorPool(U,U,U){++foreign;}
    void CallVmStringFormatter(U,U,U,U){std::abort();}
    void CallVmValueObserver(U,U,U){std::abort();}
  } ops;
  const auto check=Ops::Check;
  constexpr U h=0x1000u,m=0x2000u,scratch=0x3000u,text=0x4000u,base=0x8000u;
  for(U a:{0x82ed31b8u,0x82ed29f8u,0x82ed29c4u,0x82ed3614u,0x82ed2990u,0x82ed2e38u,0x82ed3de4u,0x82ed2ea0u,0x82ed3130u,0x82ed2de4u,0x82ed2de8u,0x82000534u})for(U i=0;i<4u;++i)ops.globals[a+i]=0u;
  ops.globals[0x82ed2ac0u]=1u;
  for(U i=0;i<4u;++i)ops.globals[0x82e30c60u+i]=0u;
  ops.WriteWord(0x82e30c60u,0x8200246du);ops.globals[0x8200246du]=0u;
  const char yes[]="true",no[]="false";
  for(U i=0;i<sizeof yes;++i)ops.globals[0x82000654u+i]=static_cast<U>(yes[i]);
  for(U i=0;i<sizeof no;++i)ops.globals[0x820474f4u+i]=static_cast<U>(no[i]);
  for(U i=0;i<4u;++i)ops.globals[0x82e33254u+i]=0u;
  ops.WriteWord(0x82e33254u,0x3800u);ops.WriteWord(0x3800u,0x3810u);ops.WriteByte(0x3810u,46u);
  const std::array<const char*,4> special{"1#QNAN","1#INF","1#IND","1#SNAN"};
  const std::array<U,4> special_addr{0x8207f98cu,0x8207f994u,0x8207f99cu,0x8207f9a4u};
  for(U i=0;i<4u;++i)for(U j=0;;++j){const auto c=static_cast<unsigned char>(special[i][j]);ops.globals[special_addr[i]+j]=c;if(!c)break;}
  constexpr std::array<const char*,15> resource_names{"resource","action","animation","font","havok","model","movie","navMesh","object","particleEffect","quickData","skeleton","sound","texture","tonemapcurve"};
  constexpr std::array<const char*,15> resource_groups{"Unknown","Actions","Animations","Fonts","Havoks","Models","Movies","NavMeshes","Objects","PclEffects","QuickDatas","Skeletons","Sounds","Textures","ToneMapCurves"};
  for(U i=0;i<15u;++i){
    const U a=0x82090000u+i*64u,b=a+32u;
    for(U j=0;j<4u;++j){ops.globals[0x82e315dcu+4u*i+j]=0u;ops.globals[0x82e315a0u+4u*i+j]=0u;}
    ops.WriteWord(0x82e315dcu+4u*i,a);ops.WriteWord(0x82e315a0u+4u*i,b);
    for(U j=0;;++j){const auto c=static_cast<unsigned char>(resource_names[i][j]);ops.globals[a+j]=c;if(!c)break;}
    for(U j=0;;++j){const auto c=static_cast<unsigned char>(resource_groups[i][j]);ops.globals[b+j]=c;if(!c)break;}
  }
  ops.WriteWord(0x82000534u,0x826b36a0u);
  InitializeOriginalVmHeapRegion(h,base,0x300040u,1u,ops);
  ops.WriteWord(m+216u,0xffffffffu);ops.WriteWord(m+232u,28u);ops.WriteByte(h,1u);
  // Instantiate the recovered registry against the actual VM value heap,
  // with exclusive initialized arena ownership before the threaded domain.
  {
    OriginalVmHeapArenaBackend<Ops,true,true,true> registry_heap(ops,h);
    OriginalVmValueHeap<Ops,decltype(registry_heap)> registry_values(ops,registry_heap,h,scratch);
    TestOriginalOwnerRegistryPool(registry_values,[&]{registry_heap.ReclaimHeap(h,1u,1u);},0x6000u);
    TestOriginalVmInstanceConstructors(registry_values,[&]{registry_heap.ReclaimHeap(h,1u,1u);},0x6000u);
    check(!ops.ReadWord(m+220u)&&!ops.ReadWord(m+236u)&&!ops.ReadWord(h+104u));
    check(!ops.lock44&&!ops.lock72&&!ops.small&&!ops.foreign);
  }
  OriginalVmSerializedHeap domain(ops,h,scratch);
  const char self_name[]="this";
  for(U i=0;i<sizeof self_name;++i)ops.globals[0x820728e8u+i]=static_cast<U>(self_name[i]);
  domain.InitializeInstanceIdentifiers();
  const U this_id=ops.ReadWord(0x82ed2de8u);check(this_id!=0u);
  for(U j=0;j<4096u;++j)ops.WriteByte(text+j,'A'+j%26u);
  constexpr U numeric=0x5100u,invalid=0x5120u,parse_scratch=0x3200u;
  const char number[]="-4294967297",bad[]="123a";
  for(U i=0;i<sizeof number;++i)ops.WriteByte(numeric+i,static_cast<unsigned char>(number[i]));
  for(U i=0;i<sizeof bad;++i)ops.WriteByte(invalid+i,static_cast<unsigned char>(bad[i]));
  constexpr U floating_text=0x5140u;
  const char fractional[]="-.125F";
  for(U i=0;i<sizeof fractional;++i)ops.WriteByte(floating_text+i,static_cast<unsigned char>(fractional[i]));
  constexpr U vector_text=0x5160u;
  const char vector_data[]="[1,-2,.5,4]";
  for(U i=0;i<sizeof vector_data;++i)ops.WriteByte(vector_text+i,static_cast<unsigned char>(vector_data[i]));
  constexpr U reference_text=0x5180u;
  const char reference_data[]="'foo-bar'";
  for(U i=0;i<sizeof reference_data;++i)ops.WriteByte(reference_text+i,static_cast<unsigned char>(reference_data[i]));
  constexpr U category_text=0x51a0u;
  const char category_data[]="MoDeL";
  for(U i=0;i<sizeof category_data;++i)ops.WriteByte(category_text+i,static_cast<unsigned char>(category_data[i]));
  constexpr U path_text=0x51c0u;
  const char path_data[]="C:/art/foo-bar.model";
  for(U i=0;i<sizeof path_data;++i)ops.WriteByte(path_text+i,static_cast<unsigned char>(path_data[i]));
  constexpr U expression=0x5200u,expression_cursor=0x5300u;
  const char expression_data[]=" 'C:/art/foo-bar.model' As MoDeL;";
  for(U i=0;i<sizeof expression_data;++i)ops.WriteByte(expression+i,static_cast<unsigned char>(expression_data[i]));
  constexpr U literals_text=0x5900u,invalid_literals=0x5a00u,this_literal=0x5a40u;
  const char literals_data[]="true, -42, .5, \"abc\", 'foo-bar', nothing, 'C:/art/foo-bar.model' as model;";
  const char invalid_data[]="false, null, !";
  const char this_data[]="this";
  for(U i=0;i<sizeof literals_data;++i)ops.WriteByte(literals_text+i,static_cast<unsigned char>(literals_data[i]));
  for(U i=0;i<sizeof invalid_data;++i)ops.WriteByte(invalid_literals+i,static_cast<unsigned char>(invalid_data[i]));
  for(U i=0;i<sizeof this_data;++i)ops.WriteByte(this_literal+i,static_cast<unsigned char>(this_data[i]));
  // Cursor is per-worker; scratch is shared only through the domain lock.
  std::atomic<bool> start{false};
  std::atomic<U> ready{0u},iterations{0u},reclaims{0u};
  constexpr U workers=6u,rounds=128u;
  std::array<std::thread,workers> threads;
  for(U worker=0;worker<workers;++worker)threads[worker]=std::thread([&,worker]{
    ++ready;while(!start.load())std::this_thread::yield();
    for(U i=0;i<rounds;++i){
      const U v=(worker*31u+i)&255u;
      const U cursor=expression_cursor+4u*worker;ops.WriteWord(cursor,expression);
      check(!domain.ParseResourceExpression(cursor,0x5400u,2u)&&ops.ReadWord(cursor)==expression);
      const U parsed_resource=domain.ParseResourceExpression(cursor,0x5400u,128u);
      check(parsed_resource&&domain.ReadDerivedReference(parsed_resource)==std::array<U,2>{0x126de0dau,5u});
      check(ops.ReadWord(cursor)==expression+sizeof expression_data-2u&&domain.DestroyValue(parsed_resource));
      const U list=0x5500u+12u*worker;
      check(domain.InitializeResourceDescriptorList(list));
      for(U j=0;j<3u;++j){
        ops.WriteWord(cursor,expression);
        const U owned=domain.ParseOwnedResourceExpression(cursor,0x5400u,128u,list,0x5600u);
        check(owned&&domain.ReadDerivedReference(owned)==std::array<U,2>{0x126de0dau,5u});
        check(domain.DestroyValue(owned)&&domain.ResourceDescriptorListCount(list)==j+1u);
        check(domain.ReadResourceDescriptorListEntry(list,j)==std::pair<std::string,U>{"C:/art/foo-bar.model",5u});
      }
      check(!domain.ReadResourceDescriptorListEntry(list,3u));
      check(domain.ClearResourceDescriptorList(list)&&domain.ResourceDescriptorListCount(list)==0u);
      check(domain.ClearResourceDescriptorList(list));
      const U literals=0x5700u+12u*worker;
      check(domain.InitializeLiteralList(literals));
      OriginalVmLiteralDiagnostic diagnostic;
      ops.WriteWord(cursor,literals_text);
      check(domain.ParseLiteralList(literals,cursor,0x5800u,128u,list,diagnostic));
      check(!diagnostic.prefix&&diagnostic.unsupported==OriginalVmLiteralKind::None&&ops.ReadByte(ops.ReadWord(cursor))==';');
      check(domain.ReadScalar(domain.ReadLiteralListEntry(literals,0u))==1u);
      check(domain.ReadScalar(domain.ReadLiteralListEntry(literals,1u))==0xffffffd6u);
      check(domain.ReadFloatBits(domain.ReadLiteralListEntry(literals,2u))==0x3f000000u);
      check(domain.ReadString(domain.ReadLiteralListEntry(literals,3u))=="abc");
      check(domain.ReadReference(domain.ReadLiteralListEntry(literals,4u))==0x126de0dau);
      check(domain.ReadReference(domain.ReadLiteralListEntry(literals,5u))==0u);
      check(domain.ReadDerivedReference(domain.ReadLiteralListEntry(literals,6u))==std::array<U,2>{0x126de0dau,5u});
      check(!domain.ReadLiteralListEntry(literals,7u));
      check(domain.ResourceDescriptorListCount(list)==1u);
      ops.WriteWord(cursor,invalid_literals);
      check(!domain.ParseLiteralList(literals,cursor,0x5800u,128u,list,diagnostic));
      check(diagnostic.prefix==0x82073414u&&diagnostic.unsupported==OriginalVmLiteralKind::None&&ops.ReadWord(cursor)==invalid_literals&&!domain.ReadLiteralListEntry(literals,0u));
      check(domain.ReadResourceDescriptorListEntry(list,0u)==std::pair<std::string,U>{"C:/art/foo-bar.model",5u});
      check(domain.ClearResourceDescriptorList(list)&&domain.ClearLiteralList(literals));
      ops.WriteWord(cursor,this_literal);
      const U self=domain.ParseLiteral(cursor,0x5800u,128u,0u,diagnostic);
      check(self&&domain.ReadInstancePath(self)==std::vector<U>{this_id}&&ops.ReadWord(cursor)==this_literal+4u);
      const U self_copy=domain.ConvertInstanceReference(self,'p'),self_ref=domain.ConvertInstanceReference(self,'r'),self_bool=domain.ConvertInstanceReference(self,'b');
      check(self_copy&&self_ref&&self_bool&&domain.ReadInstancePath(self_copy)==std::vector<U>{this_id}&&domain.ReadReference(self_ref)==this_id&&domain.ReadScalar(self_bool)==0u);
      check(domain.DestroyValue(self)&&domain.ReadInstancePath(self_copy)==std::vector<U>{this_id});
      check(domain.DestroyValue(self_copy)&&domain.DestroyValue(self_ref)&&domain.DestroyValue(self_bool));
      const std::array<U,5> archive_words{0x12345678u,3u,this_id,0u,42u};
      check(!domain.CreateInstanceFromArchiveWords(std::span<const U>{archive_words}.first(4u)));
      const U imported=domain.CreateInstanceFromArchiveWords(archive_words);
      check(imported&&domain.ReadInstancePath(imported)==std::vector<U>{42u,0u,this_id}&&ops.ReadWord(imported+16u)==0x12345678u);
      check(domain.DestroyValue(imported));

      check(!domain.CreateResourceDescriptor(reference_text,invalid));
      const U descriptor=domain.CreateResourceDescriptor(reference_text,category_text);
      check(descriptor&&domain.ReadResourceDescriptor(descriptor)==std::pair<std::string,U>{"'foo-bar'",5u});
      check(domain.ReleaseResourceDescriptor(descriptor));
      const U empty_descriptor=domain.CreateResourceDescriptor(0u,category_text);
      check(empty_descriptor&&domain.ReadResourceDescriptor(empty_descriptor)==std::pair<std::string,U>{"",5u});
      check(domain.ReleaseResourceDescriptor(empty_descriptor));
      check(!domain.CreateResourceReference(v,invalid));
      const U resource=domain.CreateResourceReference(v,category_text);check(resource&&domain.ReadDerivedReference(resource)==std::array<U,2>{v,5u});
      check(domain.ReadResourceCategoryNames(resource)==std::array<std::string,2>{"model","Models"});
      check(domain.SetReferencePath(resource,path_text)&&domain.ReadDerivedReference(resource)==std::array<U,2>{0x126de0dau,5u});
      check(domain.SetReferencePath(resource,0u)&&domain.ReadDerivedReference(resource)==std::array<U,2>{0u,5u});
      check(domain.ParseReference(resource,reference_text,parse_scratch)&&domain.ReadDerivedReference(resource)==std::array<U,2>{0x126de0dau,5u});
      check(!domain.ParseReference(resource,invalid,parse_scratch)&&domain.ReadDerivedReference(resource)==std::array<U,2>{0x126de0dau,5u});
      const U resource_int=domain.ConvertReferenceNumeric(resource,'i'),resource_string=domain.ConvertIntegerReferenceToString(resource,0x3300u);
      check(resource_int&&resource_string&&domain.ReadScalar(resource_int)==0x126de0dau&&domain.ReadString(resource_string)=="crc[0x126de0da]");
      check(domain.DestroyValue(resource_int)&&domain.DestroyValue(resource_string)&&domain.DestroyValue(resource));
      const U reference=domain.CreateReference(v);check(reference&&domain.ReadReference(reference)==v);
      check(domain.SetReferencePath(reference,path_text)&&domain.ReadReference(reference)==0x126de0dau);
      check(!domain.SetReferencePath(0u,path_text));
      check(domain.ParseReference(reference,reference_text,parse_scratch)&&domain.ReadReference(reference)==0x126de0dau);
      check(!domain.ParseReference(reference,invalid,parse_scratch)&&domain.ReadReference(reference)==0x126de0dau);
      const U rb=domain.ConvertReferenceNumeric(reference,'b'),ri=domain.ConvertReferenceNumeric(reference,'i');
      const U rr=domain.ConvertReferenceNumeric(reference,'r'),rd=domain.ConvertReferenceNumeric(reference,'d');
      check(rb&&ri&&rr&&rd&&domain.ReadScalar(rb)==1u&&domain.ReadScalar(ri)==0x126de0dau);
      check(domain.ReadReference(rr)==0x126de0dau&&domain.ReadDerivedReference(rd)==std::array<U,2>{0x126de0dau,0u});
      check(!domain.ConvertReferenceNumeric(reference,'s')&&!domain.ConvertReferenceNumeric(0u,'b'));
      check(domain.DestroyValue(rd)&&domain.DestroyValue(rr)&&domain.DestroyValue(ri)&&domain.DestroyValue(rb));
      const U rs=domain.ConvertIntegerReferenceToString(reference,0x3300u);
      check(rs&&domain.ReadString(rs)=="crc[0x126de0da]"&&domain.DestroyValue(rs));
      check(domain.DestroyValue(reference));
      for(bool four:{false,true}){
        const U vector=domain.CreateVector(four);check(vector!=0u);
        const std::array<U,4> expected{0x3f800000u,0xc0000000u,0x3f000000u,four?0x40800000u:0u};
        check(domain.ParseVector(vector,vector_text,parse_scratch)&&domain.ReadVectorBits(vector)==expected);
        check(!domain.ParseVector(vector,invalid,parse_scratch)&&domain.ReadVectorBits(vector)==expected);
        const U vs=domain.ConvertFloatingToString(vector,0x3500u);
        check(vs&&domain.ReadString(vs)==(four?"[1.00, -2.00, 0.50, 4.00]":"[1.00, -2.00, 0.50]")&&domain.DestroyValue(vs));
        check(domain.DestroyValue(vector));
      }
      check(!domain.ConvertIntegerReferenceToString(0u,0x3300u));
      const U floating=domain.CreateFloatBits(0x80000000u);check(floating&&domain.ReadFloatBits(floating)==0x80000000u);
      check(domain.ParseFloat(floating,floating_text,parse_scratch)&&domain.ReadFloatBits(floating)==0xbe000000u);
      check(!domain.ParseFloat(floating,invalid,parse_scratch)&&domain.ReadFloatBits(floating)==0xbe000000u);
      const U vi=domain.ConvertFloatNumeric(floating,'i'),vb=domain.ConvertFloatNumeric(floating,'b');
      const U v3=domain.ConvertFloatNumeric(floating,'v'),v4=domain.ConvertFloatNumeric(floating,'w');
      check(vi&&vb&&v3&&v4&&domain.ReadScalar(vi)==0u&&domain.ReadScalar(vb)==1u);
      check(domain.ReadVectorBits(v3)==std::array<U,4>{0xbe000000u,0xbe000000u,0xbe000000u,0u});
      check(domain.ReadVectorBits(v4)==std::array<U,4>{0xbe000000u,0xbe000000u,0xbe000000u,0xbe000000u});
      check(domain.DestroyValue(v4)&&domain.DestroyValue(v3)&&domain.DestroyValue(vb)&&domain.DestroyValue(vi));
      const U fs=domain.ConvertFloatingToString(floating,0x3500u);
      check(fs&&domain.ReadString(fs)=="-0.125"&&domain.DestroyValue(fs));
      check(!domain.ConvertFloatingToString(0u,0x3500u));
      check(domain.DestroyValue(floating));
      const U parsed=domain.CreateInteger(v);check(parsed&&domain.ReadScalar(parsed)==v);
      check(domain.ParseInteger(parsed,numeric,parse_scratch)&&domain.ReadScalar(parsed)==0xffffffffu);
      check(!domain.ParseInteger(parsed,invalid,parse_scratch)&&domain.ReadScalar(parsed)==0xffffffffu);
      const U is=domain.ConvertIntegerReferenceToString(parsed,0x3300u);
      check(is&&domain.ReadString(is)=="-1"&&domain.DestroyValue(is));
      check(domain.DestroyValue(parsed));
      const U b=domain.CreateByte(v);check(b&&domain.ReadScalar(b)==v);
      const U integer=domain.ConvertByte(b,'i');check(integer&&domain.ReadScalar(integer)==v);
      const U boolean=domain.ConvertByte(b,'s');check(boolean&&domain.ReadString(boolean)==(v?"true":"false"));
      const U n=std::array<U,7>{0u,1u,125u,126u,160u,4095u,4096u}[(worker+i)%7u];
      const U s=domain.CreateString(text,n);check(s!=0u);
      std::string expected;for(U j=0;j<n;++j)expected.push_back(static_cast<char>('A'+j%26u));
      check(domain.ReadString(s)==expected&&!domain.ReadScalar(s));
      check(!domain.SetString(s,text,0x10000000u)&&domain.ReadString(s)==expected);
      check(domain.SetString(s,text,7u)&&domain.ReadString(s)=="ABCDEFG");
      check(domain.DestroyValue(s)&&domain.DestroyValue(boolean)&&domain.DestroyValue(integer)&&domain.DestroyValue(b));
      ++iterations;
    }
  });
  std::thread sweeper([&]{++ready;while(!start.load())std::this_thread::yield();
    for(U i=0;i<rounds;++i){domain.Reclaim();++reclaims;std::this_thread::yield();}
  });
  while(ready.load()!=workers+1u)std::this_thread::yield();
  start=true;
  for(auto& thread:threads)thread.join();
  sweeper.join();domain.Reclaim();
  check(iterations==workers*rounds&&reclaims==rounds);
  check(!ops.ReadWord(0x82ed29f8u)&&!ops.ReadWord(0x82ed29c4u)&&!ops.ReadWord(0x82ed3614u)&&!ops.ReadWord(0x82ed2990u)&&!ops.ReadWord(0x82ed2e38u)&&!ops.ReadWord(0x82ed3de4u)&&!ops.ReadWord(0x82ed2ea0u)&&!ops.ReadWord(0x82ed3130u)&&!ops.ReadWord(0x82ed2de4u));
  check(!ops.ReadWord(h+228u)&&!ops.ReadWord(m+220u)&&!ops.ReadWord(m+236u)&&!ops.ReadWord(h+104u));
  check(!ops.lock44&&!ops.lock72&&!ops.small&&!ops.foreign);
}
