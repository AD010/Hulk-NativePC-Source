#include "../src/CityLodPolicy.h"
#include <cassert>
#include <cmath>
#include <limits>
int main(){
  using hulkpc::ScaleCityLodDistance;
  assert(ScaleCityLodDistance(50,1)==50);
  assert(ScaleCityLodDistance(50,1.5f)==75);
  assert(ScaleCityLodDistance(50,2)==100);
  assert(ScaleCityLodDistance(200,1.25f)==250);
  assert(ScaleCityLodDistance(0,2)==0);
  assert(ScaleCityLodDistance(-1,2)==-1);
  assert(ScaleCityLodDistance(50,0.5f)==50);
  assert(ScaleCityLodDistance(50,2.1f)==50);
  const float inf=std::numeric_limits<float>::infinity();
  const float nan=std::numeric_limits<float>::quiet_NaN();
  const float max=std::numeric_limits<float>::max();
  assert(ScaleCityLodDistance(inf,2)==inf);
  assert(std::isnan(ScaleCityLodDistance(nan,2)));
  assert(ScaleCityLodDistance(50,inf)==50);
  assert(ScaleCityLodDistance(50,nan)==50);
  assert(ScaleCityLodDistance(max,2)==max);
  assert(ScaleCityLodDistance(max/2,2)==max);
}
