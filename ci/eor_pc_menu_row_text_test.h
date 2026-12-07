#pragma once
#include "../native_port/src/eor_pc_menu_row_text.h"
#include <cstdlib>

inline void TestNativePcRowText() {
  using namespace hulk::eor::ui;
  auto check=[](bool ok){if(!ok)std::abort();};
  auto equals=[](const std::vector<uint16_t>& wide,std::string_view ascii){
    if(wide.size()!=ascii.size())return false;
    for(size_t i=0;i<wide.size();++i)if(wide[i]!=uint16_t(static_cast<unsigned char>(ascii[i])))return false;
    return true;
  };
  for(unsigned i=0;i<10000u;++i) {
    const std::string label="> Window resolution";
    const std::string value=std::to_string(800u+i)+"x1600 (applying)";
    const auto combined=label+" = "+value;
    const auto split=PrepareNativePcRowText(combined,label,value,true);
    check(split && split->separate_value && equals(split->label,label) && equals(split->value,value));
    const auto typed=PrepareNativePcRowText(combined,label,value,false);
    check(typed && !typed->separate_value && typed->value.empty() && equals(typed->label,combined));
    const auto category=PrepareNativePcRowText("> Display",{},{},true);
    check(category && !category->separate_value && equals(category->label,"> Display"));
  }
  check(!NativePcMenuAscii("") && !NativePcMenuAscii(std::string(256,'a')));
  check(NativePcMenuAscii(std::string(255,'a'))->size()==255u);
  for(unsigned c=0;c<256u;++c) {
    const std::string value(1,static_cast<char>(c));
    check(bool(NativePcMenuAscii(value))==(c>=32u && c<=126u));
  }
  check(!PrepareNativePcRowText("valid","bad\n","value",true));
  check(!PrepareNativePcRowText("valid","label","bad\t",true));
  check(!PrepareNativePcRowText("bad\n","label","value",false));
  check(PrepareNativePcRowText("valid","label",{},true)->separate_value==false);
}
