#pragma once
#include "eor_attribute_core.h"
#include <array>
#include <cassert>
#include <cstddef>

inline void TestOriginalAttributeCore() {
  using namespace hulk::eor::attributes;
  static_assert(AttributeCore::StaticTypeName()=="<error>" && AttributeCore::StaticTypeCode()=='?');
  static_assert(FloatValue::StaticTypeName()=="float" && FloatValue::StaticTypeCode()=='f');
  static_assert(IntValue::StaticTypeName()=="int" && IntValue::StaticTypeCode()=='i');
  static_assert(BoolValue::StaticTypeName()=="bool" && BoolValue::StaticTypeCode()=='b');
  struct Fixture : ObserverLink {
    unsigned id=0;
    unsigned* cursor=nullptr;
    std::array<unsigned,16>* log=nullptr;
    bool detach=false;
    static void Call(ObserverLink& link,AttributeCore& core) noexcept {
      auto& f=static_cast<Fixture&>(link);
      (*f.log)[(*f.cursor)++]=f.id;
      if(f.detach)core.RemoveObserver(f);
    }
  };
  BoolValue a,b;
  assert(a.References()==1 && a.Raw()==0 && a.ObserverHead()==nullptr);
  unsigned count=0;std::array<unsigned,16> log{};
  Fixture one,two,three,absent;
  const auto init=[&](Fixture& f,unsigned id){f.id=id;f.cursor=&count;f.log=&log;f.notify=Fixture::Call;};
  init(one,1);init(two,2);init(three,3);init(absent,4);
  one.next=&two;two.next=&three;one.detach=true;
  a.SetObserverHead(&one);absent.next=&one;
  a.RemoveObserver(absent);assert(absent.next==&one && a.ObserverHead()==&one);
  assert(a.Parse("TrUe") && a.Raw()==1 && a.Text()=="true");
  assert(count==3 && log[0]==1 && log[1]==2 && log[2]==3);
  assert(!one.next && a.ObserverHead()==&two);
  assert(!a.Parse(" true") && !a.Parse("false ") && !a.Parse("1") && !a.Parse(""));
  assert(count==3 && a.Raw()==1);
  assert(a.Parse("TRUE") && count==5); // equal-value assignment still notifies
  assert(a.Parse(std::string_view("FaLsE\0junk",10)) && count==7 && !a.Truth());
  b.AssignRaw(255);a.Assign(b);assert(a.Raw()==255 && a.Truth() && count==9);
  assert(b.Raw()==255 && b.ObserverHead()==nullptr);
  a.RemoveObserver(three);assert(!two.next && !three.next);
  assert(a.TakeObserverHead()==&two && !a.ObserverHead());
  assert(a.TakeObserverHead()==nullptr);
  bool destroyed=false;a.Release([&](AttributeCore& object) noexcept {assert(&object==&a && object.References()==0);destroyed=true;});assert(destroyed);
  IntValue i,j;FloatValue f,g;
  for(uint32_t v:{0u,1u,0x80000000u,0xffffffffu,0x7fc00000u,0x7f800000u,0xff800000u,0x3f800000u}){
    i.AssignBits(v);j.Assign(i);assert(j.Bits()==v && j.Truth()==(v!=0));
    f.AssignBits(v);g.Assign(f);assert(g.Bits()==v && g.Truth()==((v&0x7fffffffu)!=0));
  }
  for(unsigned v=0;v<256;++v){BoolValue x,y;x.AssignRaw(static_cast<uint8_t>(v));y.Assign(x);assert(y.Raw()==v && y.Truth()==(v!=0));}
}
