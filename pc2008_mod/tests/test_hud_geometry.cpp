#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h> // Match production SDK macro environment before the HUD header.
#endif
#include "../src/HudGeometry.h"
#include <cassert>
#include <cmath>
#include <limits>
struct V { float x,y,z,rhw,u,v; };
int main() {
    const std::uint16_t i16[]={0,2,1,3};
    const std::uint32_t i32[]={0,2,1,0xffffffffu};
    assert(hulkpc::HudIndicesInRange(i16,3,2,3));
    assert(!hulkpc::HudIndicesInRange(i16,4,2,3));
    assert(hulkpc::HudIndicesInRange(i32,3,4,3));
    assert(!hulkpc::HudIndicesInRange(i32,4,4,3));
    assert(!hulkpc::HudIndicesInRange(i16,49153,2,3));
    assert(!hulkpc::HudIndicesInRange(i16,3,1,3));
    assert(!hulkpc::HudIndicesInRange(nullptr,3,2,3));
    assert(!hulkpc::HudIndicesInRange(i16,3,2,0));
    unsigned char unaligned[sizeof(i32)+1]{};
    std::memcpy(unaligned+1,i32,sizeof(i32));
    assert(hulkpc::HudIndicesInRange(unaligned+1,3,4,3));
    assert(!hulkpc::HudIndicesInRange(unaligned+1,4,4,3));
    V a[]={{-.5f,20,.5f,1,0,0},{100,20,.5f,1,1,0}};
    assert(hulkpc::CenterHudVertices(a,2,sizeof(V),2560,1600));
    assert(std::abs(a[0].x-212.83333f)<.001f);
    assert(std::abs(a[1].x-a[0].x-100.5f)<.001f);
    assert(a[0].y==20 && a[1].u==1 && a[0].z==.5f && a[0].rhw==1);
    V b[]={{0,0,0,1,0,0},{2559,0,0,1,1,0}};
    assert(!hulkpc::CenterHudVertices(b,2,sizeof(V),2560,1600));
    assert(b[0].x==0 && b[1].x==2559);
    V c={0,0,0,1,0,0};
    assert(!hulkpc::CenterHudVertices(&c,1,sizeof(V),1600,1200));
    assert(!hulkpc::CenterHudVertices(&c,1,12,2560,1600));
    assert(!hulkpc::CenterHudVertices(&c,16385,sizeof(V),2560,1600));
    c.x=std::numeric_limits<float>::quiet_NaN();
    assert(!hulkpc::CenterHudVertices(&c,1,sizeof(V),2560,1600));
    c.x=0;c.rhw=0;
    assert(!hulkpc::CenterHudVertices(&c,1,sizeof(V),2560,1600));
}
