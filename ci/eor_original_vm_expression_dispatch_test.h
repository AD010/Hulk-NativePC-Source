#pragma once
#include "eor_original_vm_expression_dispatch.h"
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

inline void TestOriginalVmExpressionDispatch(){
  using namespace hulk::eor::source_fields;using U=std::uint32_t;using K=OriginalVmLiteralKind;
  struct Ops{
    std::map<U,U> m;std::vector<U> trace;std::vector<U> values;bool reject_append=false,fail_factory=false;
    U ReadWord(U a){return m.at(a);} U ReadByte(U a){return m.at(a)&255u;}
    void WriteWord(U a,U v){m[a]=v;}
    void ClearVmLiteralError(U e){m[e]=0;}
    bool VmLiteralErrorEmpty(U e){return !m.at(e);}
    void ReportVmLiteralError(U e,U kind,U p){m[e]=kind;trace.insert(trace.end(),{kind,p});}
    U ParseVmResourceLiteral(U& p,U owner){trace.insert(trace.end(),{1,p,owner});return 0u;}
    U CreateVmKeyword(K k){trace.insert(trace.end(),{2,static_cast<U>(k)});return fail_factory?0u:0x9000u;}
    bool TryVmNumericToken(K k,U& p,U& bits){trace.insert(trace.end(),{3,static_cast<U>(k),p});if(k==K::Float)return false;if(ReadByte(p)!=49u)return false;++p;bits=1;return true;}
    U CreateVmNumericLiteral(K k,U bits){trace.insert(trace.end(),{4,static_cast<U>(k),bits});return fail_factory?0u:0x9100u;}
    U CreateVmQuotedLiteral(K k,U p,U n){trace.insert(trace.end(),{5,static_cast<U>(k),p,n});return fail_factory?0u:0x9200u;}
    U ParseVmLiteral(U& p,U e,U owner){m[0x1004u]=p;const auto v=DispatchOriginalVmLiteral(0x1004u,e,owner,*this);p=m[0x1004u];return v;}
    bool AppendVmLiteral(U list,U v){if(reject_append)return false;values.push_back(v);m[list+4u]=static_cast<U>(values.size());return true;}
    void DestroyVmLiteral(U v){trace.insert(trace.end(),{6,v});}
    void ClearVmLiteralList(U list){for(auto v:values)DestroyVmLiteral(v);values.clear();m[list+4u]=0;}
    void Text(U p,std::string_view s){for(U i=0;i<s.size();++i)m[p+i]=static_cast<unsigned char>(s[i]);m[p+static_cast<U>(s.size())]=0;}
  } ops;
  const auto check=[](bool b){if(!b)std::abort();};
  constexpr U cursor=0x1000u,error=0x2000u,list=0x3000u,text=0x4000u,owner=0x5000u;
  const auto input=[&](std::string_view s){ops.Text(text,s);ops.m[cursor]=text;ops.m[error]=0;ops.m[list+4u]=0;ops.values.clear();ops.trace.clear();};
  struct Case{std::string_view s;K kind;U len;};
  constexpr Case cases[]={{"ON",K::True,2},{"off",K::False,3},{"TrUe,",K::True,4},{"false",K::False,5},{"nothing",K::Nothing,7},{"null",K::Null,4},{"this",K::This,4},{"trueX",K::None,0},{"1on",K::None,0},{"",K::None,0}};
  for(auto c:cases){input(c.s);const auto k=ClassifyOriginalVmKeyword(text,ops);check(k.kind==c.kind&&k.length==c.len);}
  input(" \ttrue, 1, \"hello\", 'symbol' tail");
  check(ParseOriginalVmExpressionList(list,cursor,error,owner,ops)&&ops.values.size()==4u);
  check(ops.ReadByte(ops.ReadWord(cursor))=='t'&&!ops.m[error]);
  input("true, false,");check(!ParseOriginalVmExpressionList(list,cursor,error,owner,ops)&&ops.values.empty()&&ops.m[cursor]==text&&ops.m[error]==0x82073414u);
  input("\"unterminated");check(!DispatchOriginalVmLiteral(cursor,error,owner,ops)&&ops.m[error]==0x82073464u&&ops.m[cursor]==text);
  input("'unterminated");check(!DispatchOriginalVmLiteral(cursor,error,owner,ops)&&ops.m[error]==0x82073440u&&ops.m[cursor]==text);
  input("1");ops.reject_append=true;check(!ParseOriginalVmExpressionList(list,cursor,error,owner,ops)&&ops.m[cursor]==text&&ops.m[error]==0x82073488u);
  check((ops.trace==std::vector<U>{3,6,text,3,7,text,4,7,1,6,0x9100u,0x82073488u,text}));
  ops.reject_append=false;input("false");ops.fail_factory=true;
  check(!DispatchOriginalVmLiteral(cursor,error,owner,ops)&&ops.m[cursor]==text&&ops.m[error]==0x82073414u);
}
