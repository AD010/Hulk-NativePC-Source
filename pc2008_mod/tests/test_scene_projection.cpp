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
  float input[16]={1,2,3,4,5,6,7,8,-9,10,11,12,13,14,15,16};
  float unchanged[16];std::memcpy(unchanged,input,sizeof(input));
  float result[16]{};
  const double scale=(4.0/3.0)/(2560.0/1600.0);
  assert(hulkpc::MakeHorPlusProjection(input,scale,result));
  for(unsigned i=0;i<16;++i)
    assert(result[i]==float(double(input[i])*(i%4==0?scale:1.0)));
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
