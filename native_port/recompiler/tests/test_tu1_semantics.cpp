#include "../src/game/tu1_semantics.h"
#include <array>
#include <cassert>
#include <iostream>
#include <limits>
#include <random>
using namespace hulk::xex::tu1;
int main() {
    constexpr auto inf = std::numeric_limits<float>::infinity();
    assert(OriginBits(-1.0)==0xbf800000u);
    assert(OriginBits(std::nextafter(-1.0f,0.0f))==0xc0a00000u);
    assert(OriginBits(std::nextafter(-1.0f,-inf))==0xbf800001u);
    assert(OriginBits(0.0)==0xc0a00000u);
    assert(OriginBits(inf)==0xc0a00000u);
    assert(OriginBits(-inf)==0xff800000u);
    assert(std::isnan(std::bit_cast<float>(OriginBits(std::numeric_limits<float>::quiet_NaN()))));
    const std::array<double,5> xs{-3401,-3400,-3000,-2600,-2599};
    const std::array<double,3> ys{-31,-30,-29};
    const std::array<double,5> zs{1949,1950,2200,2450,2451};
    for (auto x:xs) for (auto y:ys) for (auto z:zs)
        assert(RejectLedge(x,y,z)==(x==-3000 && y==-31 && z==2200));
    std::mt19937 rng(6534);
    for (unsigned i=0;i<100000;++i) {
        const int a=int(rng()%20001)-10000, b=int(rng()%20001)-10000, c=int(rng()%20001)-10000;
        assert(Scale(a)==std::ldexp(double(a),1));
        const int64_t exact=int64_t(a)*b+c;
        assert(Target(a,b,c)==double(float(exact)));
        const float v=float(a)/256.0f;
        const uint32_t expected=a>-256?0xc0a00000u:std::bit_cast<uint32_t>(v);
        assert(OriginBits(v)==expected);
    }
    std::cout << "300000 arithmetic checks, 75 region cases, 7 edge checks passed\n";
}
