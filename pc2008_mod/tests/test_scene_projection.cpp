#include "../src/SceneProjection.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <initializer_list>
#include <cstring>
int main(){
  using namespace hulkpc;
  for(unsigned i=0;i<16;++i) {
    bool fontCorrection=i&1, font=i&2, sceneCorrection=i&4, binding=i&8;
    assert(ProtectOriginalVertexShader(fontCorrection,font,sceneCorrection,binding)==
        ((fontCorrection&&font)||(sceneCorrection&&binding)));
  }
  assert(HasSceneProjectionBinding(true,true,3,false,252));
  assert(!HasSceneProjectionBinding(true,true,3,false,253));
  assert(!HasSceneProjectionBinding(false,true,3,false,0));
  assert(!HasSceneProjectionBinding(true,false,3,false,0));
  assert(!HasSceneProjectionBinding(true,true,2,false,0));
  assert(!HasSceneProjectionBinding(true,true,3,true,0));
  constexpr auto none=NoSceneProjectionRegister;
  for(const auto sha:{
      L"5bba1d094f6a6bdb1d9d84d34135ecb2591931137b49d5150f6e38d8d55d8f51",
      L"074bb1340d58b6d638105acb480decdb685574dcd0327d6d20f12250f8585d02",
      L"ced6267847dd3a6c6924b74322de93fdeb25548ec8046b8f11c7d7a8e38b8516",
      L"74bd16fe2d16b4ad8144a0c1a703bd6c9d68bda3404d217db02aa8ece9663fd7"}) {
    assert(VerifiedSceneProjectionRegister(sha,11,none)==11);
    assert(VerifiedSceneProjectionRegister(sha,12,none)==none);
    assert(VerifiedSceneProjectionRegister(sha,11,21)==none);
    assert(VerifiedSceneProjectionRegister(sha,none,21)==none);
  }
  constexpr auto billboard=L"d9cfd4ea1cd9f0fd280d63d02076394cba2bae3da7efd4a75b604b6335b43b54";
  assert(VerifiedSceneProjectionRegister(billboard,none,21)==21);
  assert(VerifiedSceneProjectionRegister(billboard,11,none)==none);
  assert(VerifiedSceneProjectionRegister(billboard,none,20)==none);
  for(const auto sha:{
      L"9fbf5ecc75924160204d24fb0ebe9811f435af7a27131c9808c6da8a1240d655",
      L"03b4f617f9af1c1f98d9b47c432ad64b744ffa784f3c89f1c443b2dec7e40b5d",
      L"dc36fe6f0b54be5625abea6feeef273096f1dd89ce23908dffab9138109993cb",
      L"5bba1d094f6a6bdb1d9d84d34135ecb2591931137b49d5150f6e38d8d55d8f50",L""}) {
    assert(VerifiedSceneProjectionRegister(sha,11,none)==none);
    assert(VerifiedSceneProjectionRegister(sha,none,21)==none);
  }
  float input[16]={1,2,3,4,5,6,7,8,-9,10,11,12,13,14,15,16};
  float unchanged[16];std::memcpy(unchanged,input,sizeof(input));
  float result[16]{};
  const double scale=(4.0/3.0)/(2560.0/1600.0);
  assert(MakeHorPlusProjection(input,scale,result));
  for(unsigned i=0;i<16;++i)
    assert(result[i]==float(double(input[i])*(i<4?scale:1.0)));
  // Execute the actual four-DP4 convention on non-axis-aligned input.
  const double position[4]={3.5,-2.0,0.75,1.0};
  auto dp4=[&](const float* c) {
    double out=0.0;for(unsigned i=0;i<4;++i)out+=double(c[i])*position[i];return out;
  };
  assert(std::abs(dp4(result)-dp4(input)*scale)<1e-5);
  for(unsigned r=1;r<4;++r)assert(dp4(result+4*r)==dp4(input+4*r));
  const double pixelOffset=0.001, w=dp4(input+12);
  assert(std::abs((dp4(result)+pixelOffset*w)-(dp4(input)*scale+pixelOffset*w))<1e-5);
  assert(std::memcmp(input,unchanged,sizeof(input))==0);
  float before[16];std::memcpy(before,result,sizeof(result));
  for(double bad:{0.0,0.59,1.0,1.81,std::numeric_limits<double>::infinity(),
                  std::numeric_limits<double>::quiet_NaN()}) {
    assert(!MakeHorPlusProjection(input,bad,result));
    assert(std::memcmp(before,result,sizeof(result))==0);
  }
  input[0]=FLT_MAX;
  assert(!MakeHorPlusProjection(input,1.5,result));
  input[0]=1;input[15]=std::numeric_limits<float>::quiet_NaN();
  assert(!MakeHorPlusProjection(input,scale,result));
  assert(std::memcmp(before,result,sizeof(result))==0);
}
