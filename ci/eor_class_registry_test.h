#pragma once
#include "eor_class_registry.h"
#include <cassert>

inline void TestOriginalClassRegistry() {
  using namespace hulk::eor::reflection;
  static_assert(ClassNameHash("EStorable")==0xf76b628fu);
  static_assert(ClassNameHash("EInstance")==0xac685e07u);
  static_assert(ClassNameHash("ERShaderEffect")==0x00dd78bcu);
  static_assert(ClassNameHash("einstance")!=ClassNameHash("EInstance"));
  static_assert(ClassNameHash(std::string_view("EInstance\0ignored",17))==0xac685e07u);
  static_assert(!ClassNameHash("\xff"));
  ClassRegistry registry;
  ClassDescriptor root,resource,instance,shader,duplicate;
  root.auxiliary=123u;root.type_index=0;
  assert(registry.Register(root,"EStorable",{},0,&root));
  assert(root.parent==nullptr && root.type_index==0xffffu && root.auxiliary==0);
  assert(registry.Root()==&root && registry.Head()==&root && registry.Count()==1);
  assert(registry.Register(resource,"EResource",{},0,&root));
  assert(registry.Register(instance,"EInstance",{},1,&root));
  assert(registry.Register(shader,"ERShaderEffect",{},0,&resource));
  assert(instance.registration_word==1);
  assert(registry.Find(*ClassNameHash("ERShaderEffect"))==&shader);
  assert(registry.Find(0)==nullptr);
  assert(ClassRegistry::IsA(&shader,&resource) && ClassRegistry::IsA(&shader,&root));
  assert(ClassRegistry::IsA(&root,&root) && !ClassRegistry::IsA(&resource,&shader));
  assert(!ClassRegistry::IsA(&shader,&instance) && !ClassRegistry::IsA(nullptr,&root));
  assert(registry.Register(duplicate,"ERShaderEffect",{},0,&resource));
  assert(registry.Count()==5 && registry.Head()==&duplicate && duplicate.previous==&shader);
  assert(registry.Find(shader.name_hash)==&shader);
  assert(!registry.Register(root,"EStorable",{},0,&root));
  assert(registry.Count()==5);
}
