#include "../src/FontViewport.h"
#include <cassert>
#include <limits>
int main() {
  hulkpc::FontViewportPlan p;
  assert(hulkpc::PlanFontViewport(2560,1600,-1.0f/2560,p));
  assert(p.width==2133 && p.x==213);
  assert(std::abs(double(p.pixelOffsetX)*p.width+1.0)<1e-6);
  assert(hulkpc::PlanFontViewport(1920,1080,1.0f/1920,p));
  assert(p.width==1440 && p.x==240);
  assert(std::abs(double(p.pixelOffsetX)*p.width-1.0)<1e-6);
  assert(!hulkpc::PlanFontViewport(1600,1200,0,p));
  assert(!hulkpc::PlanFontViewport(800,1000,0,p));
  assert(!hulkpc::PlanFontViewport(0,1600,0,p));
  assert(!hulkpc::PlanFontViewport(2560,1600,0.1f,p));
  assert(!hulkpc::PlanFontViewport(2560,1600,std::numeric_limits<float>::infinity(),p));
  assert(hulkpc::AllowsFontViewport(false,0,0,0,0,2560,1600));
  assert(hulkpc::AllowsFontViewport(true,0,0,2560,1600,2560,1600));
  assert(!hulkpc::AllowsFontViewport(true,213,0,2346,1600,2560,1600));
  assert(!hulkpc::AllowsFontViewport(true,0,0,2560,1599,2560,1600));
  assert(!hulkpc::AllowsFontViewport(true,-1,0,2560,1600,2560,1600));
  assert(!hulkpc::AllowsFontViewport(false,0,0,0,0,0,1600));
}
