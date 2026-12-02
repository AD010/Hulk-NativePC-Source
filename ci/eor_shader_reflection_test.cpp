#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
// Reproduce the legacy Win32 minwindef.h macro even on Linux source CI.
// Include the camera header FIRST, so its pragma once cannot hide a collision.
#pragma push_macro("near")
#undef near
#define near
#include "../native_port/src/native_camera_projection.h"
#pragma pop_macro("near")
#include "../native_port/src/eor_shader_reflection.h"
#include "../native_port/src/eor_clip_coverage.h"
#include <cassert>
#include <limits>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>
using namespace hulk::eor::aot;
static void W(std::vector<uint8_t>& b,uint32_t x){
  for(int k=0;k<4;++k)b.push_back(uint8_t(x>>(8*k)));
}
static void Entry(std::vector<uint8_t>& b,uint8_t key,int stage,bool projection){
  for(int k=0;k<32;++k)b.push_back(key);
  W(b,uint32_t(stage));
  W(b,projection?11:UINT32_MAX);W(b,projection?4:0);
  W(b,projection?7:UINT32_MAX);W(b,projection?3:0);
  for(int i=0;i<2;++i){W(b,UINT32_MAX);W(b,0);}
}
int main(){
  // Pixel-space UI projection in either original matrix convention.
  using hulk::camera::IsOriginalPixelSpaceProjection;
  std::array<float,16> ortho{2.f/1280,0,0,-1,0,-2.f/720,0,1,
                              0,0,1,0,0,0,0,1};
  assert(IsOriginalPixelSpaceProjection(ortho,1280,720));
  auto transposed=ortho;
  for(size_t row=0;row<4;++row)for(size_t col=0;col<4;++col)
    transposed[row*4+col]=ortho[col*4+row];
  assert(IsOriginalPixelSpaceProjection(transposed,1280,720));
  assert(!IsOriginalPixelSpaceProjection(ortho,1280,800));
  // D3D-era UI projection can contain the pixel-center translation.
  for(const auto dims:std::array<std::array<uint32_t,2>,5>{{{1280,720},{2560,1600},{640,480},{1920,1080},{1024,1024}}}) {
    const auto [width,height]=dims;
    for(float xs:{-1.f,1.f})for(float ys:{-1.f,1.f}) {
      const std::array<float,16> base{xs*2.f/width,0,0,-xs,0,ys*2.f/height,0,-ys,0,0,1,0,0,0,0,1};
      for(float shift:{0.f,-.5f,.5f}) {
        auto shifted=base;
        shifted[3]+=shift*shifted[0];shifted[7]+=shift*shifted[5];
        assert(IsOriginalPixelSpaceProjection(shifted,width,height));
        auto row_matrix=shifted;
        for(size_t row=0;row<4;++row)for(size_t col=0;col<4;++col)
          row_matrix[row*4+col]=shifted[col*4+row];
        assert(IsOriginalPixelSpaceProjection(row_matrix,width,height));
      }
      auto shifted=base;
      shifted[3]-=.5f*shifted[0];shifted[7]+=.5f*shifted[5];
      assert(!IsOriginalPixelSpaceProjection(shifted,width,height));
      shifted=base;shifted[3]+=.25f*shifted[0];shifted[7]+=.25f*shifted[5];
      assert(!IsOriginalPixelSpaceProjection(shifted,width,height));
      shifted=base;shifted[3]+=shifted[0];shifted[7]+=shifted[5];
      assert(!IsOriginalPixelSpaceProjection(shifted,width,height));
      shifted=base;shifted[3]-=.5f*shifted[0];
      assert(!IsOriginalPixelSpaceProjection(shifted,width,height));
    }
  }
  auto changed=ortho;changed[12]=0.1f;
  assert(!IsOriginalPixelSpaceProjection(changed,1280,720));
  changed=ortho;changed[3]=0.f;
  assert(!IsOriginalPixelSpaceProjection(changed,1280,720));
  changed=ortho;changed[1]=0.01f;
  assert(!IsOriginalPixelSpaceProjection(changed,1280,720));
  changed=ortho;changed[10]=std::numeric_limits<float>::quiet_NaN();
  assert(!IsOriginalPixelSpaceProjection(changed,1280,720));
  // Screen triangles may cover or cross the canvas with every vertex
  // outside it. Keep the proven orthographic matrix and reject disjoint
  // triangles, invalid indices, non-unit W and malformed coordinates.
  {
    using hulk::eor::native::IntersectsOriginalPixelSpaceCanvas;
    const std::array<uint32_t,3> tri{0,1,2};
    std::array<std::array<float,4>,3> p{{{-100,-100,0,1},{2700,-100,0,1},{-100,1600,0,1}}};
    assert(IntersectsOriginalPixelSpaceCanvas(p,tri,1280,720));
    p={{{-100,20,0,1},{20,-100,0,1},{-100,-100,0,1}}};
    assert(!IntersectsOriginalPixelSpaceCanvas(p,tri,1280,720));
    p={{{-100,100,0,1},{1400,100,0,1},{-100,200,0,1}}};
    assert(IntersectsOriginalPixelSpaceCanvas(p,tri,1280,720));
    p={{{100,100,0,1},{1400,100,0,1},{-100,200,0,1}}};
    assert(IntersectsOriginalPixelSpaceCanvas(p,tri,1280,720));
    assert(!IntersectsOriginalPixelSpaceCanvas(p,std::array<uint32_t,3>{0,1,3},1280,720));
    assert(!IntersectsOriginalPixelSpaceCanvas(p,std::array<uint32_t,2>{0,1},1280,720));
    assert(!IntersectsOriginalPixelSpaceCanvas(p,tri,0,720));
    p[2][3]=2.f;assert(!IntersectsOriginalPixelSpaceCanvas(p,tri,1280,720));
    p[2][3]=1.f;p[2][0]=std::numeric_limits<float>::quiet_NaN();
    assert(!IntersectsOriginalPixelSpaceCanvas(p,tri,1280,720));
    p[2][0]=6000.f;assert(!IntersectsOriginalPixelSpaceCanvas(p,tri,1280,720));
  }
  auto path=std::filesystem::temp_directory_path()/"hulk_reflection_synthetic.bin";
  std::vector<uint8_t> b{'H','E','O','R','R','E','F','1'};
  W(b,2);W(b,1);Entry(b,0x11,1,true);Entry(b,0x22,2,false);
  auto write=[&]{std::ofstream f(path,std::ios::binary|std::ios::trunc);
    f.write((char*)b.data(),b.size());};write();
  ReflectionBank bank;bank.Load(path);assert(bank.size()==2);
  Digest vs{},ps{};vs.fill(0x11);ps.fill(0x22);
  auto v=bank.Find(vs,Stage::Vertex);
  assert(v && v->view_projection.Present() && v->view_projection.index==11);
  assert(v->world.Present() && v->world.index==7 &&
         v->world.count==3);
  assert(!v->previous_world.Present());
  assert(!bank.Find(vs,Stage::Pixel));
  assert(bank.Find(ps,Stage::Pixel) && !bank.Find(ps,Stage::Pixel)->view_projection.Present());
  b[16+36+4]=0xff;write();
  bool failed=false;try{bank.Load(path);}catch(const std::invalid_argument&){failed=true;}
  assert(failed && bank.Find(vs,Stage::Vertex)->view_projection.index==11);
  b.resize(b.size()-1);write();failed=false;
  try{bank.Load(path);}catch(const std::invalid_argument&){failed=true;}
  assert(failed && bank.size()==2);
  std::filesystem::remove(path);
}
