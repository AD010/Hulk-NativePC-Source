#include "../native_port/src/eor_native_scene_submission.h"
#include <cstdlib>
#include <cstdint>
#include <iostream>
#include <vector>
using namespace hulk::eor::native;
static void Check(bool ok){if(!ok)std::abort();}
struct Frame {unsigned world=17,samples=4,composite=18,backbuffer=19;};
struct Draw {uint64_t source_frame=7;uint32_t source_ordinal=0;};
struct Backend {
  std::vector<int> trace;
  int fail=-1;
  bool Step(int n){trace.push_back(n);return n!=fail;}
  bool BeginScene(unsigned w,unsigned s){Check(w==17 && s==4);return Step(-2);}
  bool DrawIndexed(const Draw& d){return Step(int(d.source_ordinal));}
  bool ResolveScene(unsigned w){Check(w==17);return Step(-3);}
  bool Composite(unsigned c,unsigned b){Check(c==18 && b==19);return Step(-4);}
  void AbortScene() noexcept {trace.push_back(-5);}
};
using Session=NativeSceneSubmission<Frame,Draw,Backend>;
template<class F> static void Throws(F f){bool threw=false;try{f();}catch(const std::exception&){threw=true;}Check(threw);}
int main(){
  Frame frame;
  std::vector<Draw> draws(97);
  for(uint32_t i=0;i<draws.size();++i)draws[i].source_ordinal=i;
  std::vector<int> expected{-2};for(int i=0;i<97;++i)expected.push_back(i);expected.push_back(-3);expected.push_back(-4);
  uint32_t rng=1;
  for(unsigned trial=0;trial<10000;++trial){
    Backend b;Session s(frame,b);s.Begin();
    size_t cursor=0;
    while(cursor<draws.size()){
      rng=rng*1664525u+1013904223u;
      const auto count=std::min<size_t>(1+(rng%19),draws.size()-cursor);
      s.Append(cursor,std::span<const Draw>(draws).subspan(cursor,count));cursor+=count;
      Check(s.Recorded()==cursor && b.trace.size()==cursor+1 && b.trace.back()==int(cursor-1));
    }
    s.Finish(draws.size());Check(b.trace==expected);Throws([&]{s.Finish(draws.size());});Check(b.trace==expected);
  }
  for(int fail=-4;fail<97;++fail){
    if(fail==-1)continue;
    Backend b;b.fail=fail;Session s(frame,b);
    Throws([&]{s.Begin();s.Append(0,draws);s.Finish(draws.size());});
    Check(b.trace.back()==-5);const auto old=b.trace;Throws([&]{s.Begin();});Throws([&]{s.Append(s.Recorded(),{});});Throws([&]{s.Finish(draws.size());});s.Abort();Check(b.trace==old);
  }
  {Backend b;{Session s(frame,b);s.Begin();s.Append(0,std::span<const Draw>(draws).first(3));}Check((b.trace==std::vector<int>{-2,0,1,2,-5}));}
  {Backend b;Session s(frame,b);s.Begin();Throws([&]{s.Append(1,draws);});Check((b.trace==std::vector<int>{-2,-5}));}
  {Backend b;Session s(frame,b);s.Begin();s.Append(0,std::span<const Draw>(draws).first(3));Throws([&]{s.Finish(4);});Check((b.trace==std::vector<int>{-2,0,1,2,-5}));}
  {Backend b;Session s(frame,b);s.Begin();s.Finish(0);Check((b.trace==std::vector<int>{-2,-3,-4}));}
  std::cout<<"10000 segmented scene traces, failure at each GPU stage, continuity and rollback passed\n";
}
