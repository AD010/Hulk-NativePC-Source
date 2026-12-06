#pragma once
#include "eor_original_vm_reference_ops.h"
#include <array>
#include <string_view>
#include <utility>

namespace hulk::eor::source_fields {
template<class Ops> std::uint32_t SkipOriginalVmExpressionSpace(std::uint32_t p,Ops& ops){
  for(;;){const auto c=ops.ReadByte(p);if(!c||c>32u)return p;++p;}
}
enum class OriginalVmLiteralKind : std::uint32_t { None,False,True,Nothing,Null,This,Float,Integer,String,Symbol };
struct OriginalVmKeyword { OriginalVmLiteralKind kind=OriginalVmLiteralKind::None;std::uint32_t length=0; };
// USA 826EBA88: exact ASCII keyword, no prefix match. Null and This
// have a different 24-byte class; never substitute an empty reference.
template<class Ops> OriginalVmKeyword ClassifyOriginalVmKeyword(std::uint32_t p,Ops& ops){
  p=SkipOriginalVmExpressionSpace(p,ops);
  const auto n=OriginalVmIdentifierLength(p,ops);
  using K=OriginalVmLiteralKind;
  constexpr std::array<std::pair<std::string_view,K>,7> names{{{"on",K::True},{"off",K::False},{"true",K::True},{"false",K::False},{"nothing",K::Nothing},{"null",K::Null},{"this",K::This}}};
  for(const auto& [name,kind]:names){
    if(name.size()!=n)continue;
    std::uint32_t i=0;for(;i<n;++i){auto c=ops.ReadByte(p+i);if(c>=65u&&c<=90u)c+=32u;if(c!=static_cast<unsigned char>(name[i]))break;}
    if(i==n)return {kind,n};
  }
  return {};
}
// 826EBA88 keyword factory boundary. This must perform the original
// constructor + binding; allocation failure must not call its binder.
// This guard deliberately excludes the original unsafe null bind.
template<class Ops> std::uint32_t ParseOriginalVmKeywordBoundary(std::uint32_t& p,Ops& ops){
  const auto start=SkipOriginalVmExpressionSpace(p,ops);const auto k=ClassifyOriginalVmKeyword(start,ops);
  if(k.kind==OriginalVmLiteralKind::None)return 0u;
  const auto value=ops.CreateVmKeyword(k.kind);
  if(value)p=start+k.length;
  return value;
}
// USA 826EC680. Recover selection, ordering, quote spans, diagnostic
// precedence and cursor publication, leaving factory/parser/error text
// implementations explicit. Local cursor is not published on failure.
// Input and error objects valid, callbacks synchronous and non-reentrant.
// TryVmNumericToken advances p only on success, as original tokenizers.
// CreateVmQuotedLiteral consumes a readable span synchronously.
template<class Ops> std::uint32_t DispatchOriginalVmLiteral(std::uint32_t cursor,std::uint32_t error,std::uint32_t owner,Ops& ops){
  using K=OriginalVmLiteralKind;
  const auto initial=ops.ReadWord(cursor);auto p=SkipOriginalVmExpressionSpace(initial,ops);
  ops.ClearVmLiteralError(error);
  const auto c=ops.ReadByte(p);std::uint32_t value=0;
  const bool id=(c>=65u&&c<=90u)||(c>=97u&&c<=122u)||c==95u;
  if(id){value=ops.ParseVmResourceLiteral(p,owner);if(!value)value=ParseOriginalVmKeywordBoundary(p,ops);}
  else if((c>=48u&&c<=57u)||c==43u||c==45u||c==46u){
    std::uint32_t bits=0;
    if(ops.TryVmNumericToken(K::Float,p,bits))value=ops.CreateVmNumericLiteral(K::Float,bits);
    else if(ops.TryVmNumericToken(K::Integer,p,bits))value=ops.CreateVmNumericLiteral(K::Integer,bits);
  }else if(c==34u||c==39u){
    if(c==39u)value=ops.ParseVmResourceLiteral(p,owner);
    if(!value){
      const auto start=p;
      if(ops.ReadByte(p)==c){
        const auto text=++p;while(ops.ReadByte(p)&&ops.ReadByte(p)!=c)++p;
        if(ops.ReadByte(p)==c){value=ops.CreateVmQuotedLiteral(c==34u?K::String:K::Symbol,text,p-text);++p;}
        else ops.ReportVmLiteralError(error,c==34u?0x82073464u:0x82073440u,start);
      }else ops.ReportVmLiteralError(error,0x82073440u,start);
    }
  }
  if(value)ops.WriteWord(cursor,p);
  else if(ops.VmLiteralErrorEmpty(error))ops.ReportVmLiteralError(error,0x82073414u,initial);
  return value;
}
// USA 826ECA70: comma-delimited literal list. No closing delimiter is
// consumed. Whitespace after the last value IS consumed. A trailing
// comma requires another literal. Failure destroys the entire list,
// including preexisting entries, preserves the outer cursor, and only
// generates a list diagnostic if the dispatcher did not supply one.
// Append failure is a native guard (original insertion is unsafe).
// Caller supplies exclusive valid initialized list and live value tokens.
template<class Ops> bool ParseOriginalVmExpressionList(std::uint32_t list,std::uint32_t cursor,std::uint32_t error,std::uint32_t owner,Ops& ops){
  const auto initial=ops.ReadWord(cursor);auto p=initial;bool ok=true;
  for(;;){
    p=SkipOriginalVmExpressionSpace(p,ops);
    const auto v=ops.ParseVmLiteral(p,error,owner);
    if(!v){ok=false;break;}
    if(!ops.AppendVmLiteral(list,v)){ops.DestroyVmLiteral(v);ok=false;break;}
    p=SkipOriginalVmExpressionSpace(p,ops);
    if(ops.ReadByte(p)!=44u)break;
    ++p;
  }
  if(!ok||!ops.ReadWord(list+4u))ops.ClearVmLiteralList(list);
  if(!ops.ReadWord(list+4u)){
    if(ops.VmLiteralErrorEmpty(error))ops.ReportVmLiteralError(error,0x82073488u,initial);
    return false;
  }
  ops.WriteWord(cursor,p);return true;
}
} // namespace hulk::eor::source_fields
