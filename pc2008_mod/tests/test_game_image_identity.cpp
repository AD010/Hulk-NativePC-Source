#include "../src/GameImageIdentity.h"
#include <cassert>
#include <cstring>
int main(){
  const char hex[]="6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233";
  auto digit=[](char c){return c<='9'?c-'0':c-'a'+10;};
  std::uint8_t digest[32]{};
  for(unsigned i=0;i<32;++i)digest[i]=std::uint8_t(16*digit(hex[2*i])+digit(hex[2*i+1]));
  assert(hulkpc::MatchesOriginalGameDigest(digest,sizeof(digest)));
  assert(!hulkpc::MatchesOriginalGameDigest(nullptr,32));
  assert(!hulkpc::MatchesOriginalGameDigest(digest,31));
  assert(!hulkpc::MatchesOriginalGameDigest(digest,33));
  for(unsigned i=0;i<32;++i){
    for(unsigned bit=0;bit<8;++bit){
      digest[i]^=std::uint8_t(1u<<bit);
      assert(!hulkpc::MatchesOriginalGameDigest(digest,sizeof(digest)));
      digest[i]^=std::uint8_t(1u<<bit);
    }
  }
}
