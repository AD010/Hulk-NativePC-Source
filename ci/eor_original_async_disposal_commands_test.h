#pragma once
#include "eor_original_async_disposal_commands.h"
#include <map>
#include <cstdlib>

inline void TestOriginalAsyncDisposalCommands(){
  using U=std::uint32_t;using namespace hulk::eor::source_fields;
  struct Ops{
    std::map<U,U> m; U releases=0,signals=0,prepares=0,executes=0,resolves=0,callbacks=0,functions=0,result=0,replacement=0,resolved=0;
    static void Check(bool b){if(!b)std::abort();}
    U ReadWord(U a){return m.at(a);}
    U ReadByte(U a){return ReadWord(a)>>24u;}
    void WriteWord(U a,U v){m[a]=v;}
    void ReleaseVmValue(U p,U n,U b){Check(p==0x6000u&&n==36u&&b==36u&&!releases);++releases;}
    U CallOriginalDisposalSemaphoreSignal(U h,U n,U prev){Check(h==0x7777u&&n==1u&&!prev&&releases==1u);++signals;return result;}
    void CallOriginalDisposalPrepare(U f,U p,U a,U b){Check(f==0x1111u&&p==0x8000u&&a==0xabcdu&&!b&&!releases);++prepares;if(replacement)m[0x601cu]=replacement;}
    U CallOriginalDisposalExecute(U f,U p,U a,U b){Check(prepares==1u&&!releases&&p==(replacement?replacement:0x8000u)&&f==(replacement?0x3333u:0x2222u)&&a==0x9000u&&b==0xcafeu);++executes;return result;}
    U CallOriginalDisposalResolve(U p,U a){Check(p==0x9000u&&a==0x82e7c9c0u&&!releases);++resolves;return resolved;}
    void CallOriginalDisposalResolved(U p){Check(resolves==1u&&p==resolved&&!releases);++callbacks;}
    U CallOriginalDisposalFunction(U f,U a){Check(f==0x4444u&&a==0x9000u&&!releases);++functions;return result;}
  };
  constexpr U worker=0x20004u,cmd=0x6000u;
  for(U mode=0;mode<64u;++mode)for(U opcode=0;opcode<=9u;++opcode){
    Ops o;const U ticket=(mode&1u)?255u:0u,status=worker+92u+12u*ticket,slot=worker+84u+12u*ticket;
    const bool retained=bool(mode&2u);o.result=(mode&4u)?0xffffffffu:0u;o.replacement=(mode&8u)?0x8100u:0u;o.resolved=(mode&16u)?0x8800u:0u;
    if(mode&32u)o.result=1u;
    o.m={{cmd,opcode},{cmd+12u,ticket},{cmd+16u,0xabcdu},{cmd+20u,0xcafeu},{cmd+24u,retained?0xff123456u:0x00123456u},{cmd+28u,opcode==8u?0x4444u:0x8000u},{cmd+32u,0x9000u},{0x8000u,0xa000u},{0xa00cu,0x1111u},{0xa004u,0x2222u},{0x8100u,0xa100u},{0xa104u,0x3333u},{0x9000u,0x7777u},{status,0x1234u},{slot,0x5678u}};
    const bool known=opcode==1u||opcode==4u||opcode==5u||opcode==6u||opcode==8u;
    const auto before=o.m;Ops::Check(ExecuteOriginalDisposalAdditionalCommand(worker,cmd,o)==known);
    if(!known){Ops::Check(o.m==before&&!o.releases);continue;}
    Ops::Check(o.releases==U(opcode==1u||!retained));
    Ops::Check(o.signals==U(opcode==1u)&&o.prepares==U(opcode==4u||opcode==5u)&&o.executes==o.prepares&&o.resolves==U(opcode==6u)&&o.callbacks==U(opcode==6u&&o.resolved)&&o.functions==U(opcode==8u));
    Ops::Check(o.ReadWord(status)==((opcode==5u||opcode==6u)?2u:0x1234u));
    Ops::Check(o.ReadWord(slot)==(opcode==5u?o.result:0x5678u));
    Ops::Check(o.ReadWord(cmd+20u)==((opcode==4u||opcode==5u||opcode==8u)?o.result:0xcafeu));
  }
}
