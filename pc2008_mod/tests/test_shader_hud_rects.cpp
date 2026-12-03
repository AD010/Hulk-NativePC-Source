#include "../src/ShaderHudRects.h"
#include <cassert>
#include <limits>
int main(){
  using namespace hulkpc;
  constexpr auto screen=L"03b4f617f9af1c1f98d9b47c432ad64b744ffa784f3c89f1c443b2dec7e40b5d";
  constexpr auto textured=L"dc36fe6f0b54be5625abea6feeef273096f1dd89ce23908dffab9138109993cb";
  constexpr auto color=L"8f68f0524742d1a07dcf7aa8ed4f029d40aa36219db4b07f51d148dba40b2032";
  constexpr auto texture=L"23a115b4b170b491240e2bff65f501b3d0f4632e58118140ba4b4a1022012852";
  constexpr auto renderer=L"9fb5c13d7bbf61c7965ab8fc31f259838cbb89fd9806532ed0167324f55b6ce8";
  constexpr auto movie=L"0d0a9feabc13826421a379048ab397326fe7f8c5b9828f8713c65cd6ff3e3544";
  auto n=OriginalHudRectVS(screen),c=OriginalHudRectVS(textured);
  assert(n==HudRectKind::Normalized && c==HudRectKind::Clip);
  assert(MatchesOriginalHudRectPS(n,color) && MatchesOriginalHudRectPS(c,texture));
  assert(!MatchesOriginalHudRectPS(n,renderer) && !MatchesOriginalHudRectPS(c,movie));
  assert(!MatchesOriginalHudRectPS(n,texture) && !MatchesOriginalHudRectPS(c,color));
  assert(OriginalHudRectVS(L"")==HudRectKind::None);
  float quad[4][4]={{.2f,.3f,0,1},{.8f,.3f,0,1},{.2f,.7f,0,1},{.8f,.7f,0,1}};
  auto strip=HudRectTopology::Strip,list=HudRectTopology::List,fan=HudRectTopology::Fan;
  assert(IsPartialHudRect(n,strip,quad,4,16,0,4));
  uint16_t idx[]={0,1,2,2,1,3};
  assert(IsPartialHudRect(n,list,quad,4,16,0,4,idx,2));
  uint32_t fidx[]={0,1,3,2};
  assert(IsPartialHudRect(n,fan,quad,4,16,0,4,fidx,4));
  uint16_t exterior[]={0,1,2,0,1,3};
  assert(!IsPartialHudRect(n,list,quad,4,16,0,4,exterior,2));
  idx[5]=4;assert(!IsPartialHudRect(n,list,quad,4,16,0,4,idx,2));idx[5]=3;
  assert(!IsPartialHudRect(n,strip,quad,4,16,1,4));
  assert(!IsPartialHudRect(n,strip,quad,4,16,0,2));
  quad[3][1]=.6f;assert(!IsPartialHudRect(n,strip,quad,4,16,0,4));quad[3][1]=.7f;
  quad[3][2]=.1f;assert(!IsPartialHudRect(n,strip,quad,4,16,0,4));quad[3][2]=0;
  quad[3][3]=2;assert(!IsPartialHudRect(n,strip,quad,4,16,0,4));quad[3][3]=1;
  quad[3][0]=std::numeric_limits<float>::quiet_NaN();assert(!IsPartialHudRect(n,strip,quad,4,16,0,4));quad[3][0]=.8f;
  float full[4][4]={{0,0,0,1},{1,0,0,1},{0,1,0,1},{1,1,0,1}};
  assert(!IsPartialHudRect(n,strip,full,4,16,0,4));
  full[0][1]=full[1][1]=.2f;full[2][1]=full[3][1]=.8f;
  assert(!IsPartialHudRect(n,strip,full,4,16,0,4));
  float clip[4][3]={{-.8f,-.4f,0},{.8f,-.4f,0},{-.8f,.4f,0},{.8f,.4f,0}};
  assert(IsPartialHudRect(c,strip,clip,4,12,0,3));
  assert(!IsPartialHudRect(n,strip,clip,4,12,0,3));
}
