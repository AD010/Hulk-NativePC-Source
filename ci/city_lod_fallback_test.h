#pragma once
#include "../native_port/src/eor_original_city_lod.h"
#include <cstdlib>
#include <limits>
#include <bit>
inline void TestCityLodFallback() {
  using namespace hulk::eor::world;
  const auto check=[](bool value){if(!value)std::abort();};
  for(uint32_t result=0;result<3;++result)
    for(unsigned i=0;i<=256;++i) {
      const double scale=1.0+double(i)/64.0;
      const auto bits=ScaleCityLodFallback(result,kCityLodDefault,scale);
      if(result || !i)check(!bits);
      else check(bits && *bits==std::bit_cast<uint32_t>(50.0f*static_cast<float>(scale)));
      for(uint32_t value:{0u,0x43480000u,0x44480000u,0x7f800000u,0x7fc00000u})
        check(!ScaleCityLodFallback(result,value,scale));
    }
  for(double scale:{-1.0,0.0,5.0001,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})
    check(!ScaleCityLodFallback(0,kCityLodDefault,scale));
  for(uint32_t stack:{0x1000u,0x7018ed00u,0xffffffa0u}) {
    check(CityLodFallbackCall(kCityLodReturn,stack,kCityLodHash,stack+80u));
    for(int i=-16;i<=16;++i)if(i)
      check(!CityLodFallbackCall(kCityLodReturn,stack,kCityLodHash,stack+80u+static_cast<uint32_t>(i)));
  }
  check(!CityLodFallbackCall(kCityLodReturn,0,kCityLodHash,80));
  check(!CityLodFallbackCall(kCityLodReturn,0xfffffff0u,kCityLodHash,64));
  check(!CityLodFallbackCall(0x822a1c30u,0x1000u,kCityLodHash,0x1050u));
  check(!CityLodFallbackCall(kCityLodReturn,0x1000u,0u,0x1050u));
  check(!CityLodFallbackCall(kCityLodReturn,0x1001u,kCityLodHash,0x1051u));
  auto no_read=[](uint32_t,std::byte*,size_t) noexcept {return false;};
  check(!VerifyCityLodFallbackSource(no_read));
}
