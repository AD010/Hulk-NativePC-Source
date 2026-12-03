#include "../src/SceneProjection.h"
#include <cassert>
#include <cmath>
#include <limits>
#include <initializer_list>
#include <cstring>
int main(){
  for(unsigned i=0;i<16;++i) {
    bool fontCorrection=i&1, font=i&2, sceneCorrection=i&4, binding=i&8;
    assert(hulkpc::ProtectOriginalVertexShader(fontCorrection,font,sceneCorrection,binding)==
        ((fontCorrection&&font)||(sceneCorrection&&binding)));
  }
  assert(hulkpc::HasSceneProjectionBinding(true,true,3,false,252));
  assert(!hulkpc::HasSceneProjectionBinding(true,true,3,false,253));
  assert(!hulkpc::HasSceneProjectionBinding(false,true,3,false,0));
  assert(!hulkpc::HasSceneProjectionBinding(true,false,3,false,0));
  assert(!hulkpc::HasSceneProjectionBinding(true,true,2,false,0));
  assert(!hulkpc::HasSceneProjectionBinding(true,true,3,true,0));
  assert(hulkpc::HasVerifiedSceneProjection(true,11,7,true));
  assert(!hulkpc::HasVerifiedSceneProjection(true,11,7,false));
  assert(!hulkpc::HasVerifiedSceneProjection(false,11,7,true));
  assert(!hulkpc::HasVerifiedSceneProjection(true,10,7,true));
  assert(!hulkpc::HasVerifiedSceneProjection(true,11,8,true));
  assert(hulkpc::IsOriginalSceneProjectionShader(L"5bba1d094f6a6bdb1d9d84d34135ecb2591931137b49d5150f6e38d8d55d8f51"));
  assert(!hulkpc::IsOriginalSceneProjectionShader(L"5bba1d094f6a6bdb1d9d84d34135ecb2591931137b49d5150f6e38d8d55d8f50"));
  assert(!hulkpc::IsOriginalSceneProjectionShader(L""));
  float input[16]={1,2,3,4,5,6,7,8,-9,10,11,12,13,14,15,16};
  float unchanged[16];std::memcpy(unchanged,input,sizeof(input));
  float result[16]{};
  const double scale=(4.0/3.0)/(2560.0/1600.0);
  assert(hulkpc::MakeHorPlusProjection(input,scale,result));
  for(unsigned i=0;i<16;++i)
    assert(result[i]==float(double(input[i])*(i<4?scale:1.0)));
  // Execute the actual four-DP4 convention on non-axis-aligned input.
  // Preserve Y, Z, W exactly, including off-diagonal/translation terms.
  const double position[4]={3.5,-2.0,0.75,1.0};
  auto dp4=[&](const float* c) {
    double out=0.0;for(unsigned i=0;i<4;++i)out+=double(c[i])*position[i];return out;
  };
  assert(std::abs(dp4(result)-dp4(input)*scale)<1e-5);
  for(unsigned r=1;r<4;++r)assert(dp4(result+4*r)==dp4(input+4*r));
  // The original final MAD applies the same pixel-center correction after
  // projection, so its offset must not be multiplied by Hor+.
  const double pixelOffset=0.001, w=dp4(input+12);
  assert(std::abs((dp4(result)+pixelOffset*w)-(dp4(input)*scale+pixelOffset*w))<1e-5);
  assert(std::memcmp(input,unchanged,sizeof(input))==0);
  float before[16];std::memcpy(before,result,sizeof(result));
  for(double bad:{0.0,0.59,1.0,1.81,std::numeric_limits<double>::infinity(),
                  std::numeric_limits<double>::quiet_NaN()}) {
    assert(!hulkpc::MakeHorPlusProjection(input,bad,result));
    assert(std::memcmp(before,result,sizeof(result))==0);
  }
  input[0]=FLT_MAX;
  assert(!hulkpc::MakeHorPlusProjection(input,1.5,result));
  input[0]=1;input[15]=std::numeric_limits<float>::quiet_NaN();
  assert(!hulkpc::MakeHorPlusProjection(input,scale,result));
  assert(std::memcmp(before,result,sizeof(result))==0);
}
