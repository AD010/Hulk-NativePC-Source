#include "rex/cvar.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>

namespace {
struct StartupProbe {
  explicit StartupProbe(const char* label) {
    std::fprintf(stderr,"[CVAR] %s\n",label);
    std::fflush(stderr);
  }
};
StartupProbe cvar_global_before{"global-before"};
}

REXCVAR_DEFINE_BOOL(test_static_bool,false,"test","test");
namespace { StartupProbe cvar_probe_0{"global-bool"}; }
REXCVAR_DEFINE_INT32(test_static_int,7,"test","test");
namespace { StartupProbe cvar_probe_1{"global-int"}; }
REXCVAR_DEFINE_INT32(test_static_ranged,5,"test","range").range(2,8);
REXCVAR_DEFINE_DOUBLE(test_static_double,1.5,"test","test");
namespace { StartupProbe cvar_probe_2{"global-double"}; }
REXCVAR_DEFINE_STRING(test_static_string,"default","test","test");
namespace { StartupProbe cvar_probe_3{"global-string"}; }

int main() {
  std::fputs("[CVAR] entered main\n",stderr); std::fflush(stderr);
  assert(rex::cvar::ValueBase::Registry().at("test_static_bool")==&test_static_bool);
  assert(rex::cvar::ValueBase::Registry().at("test_static_int")==&test_static_int);
  assert(rex::cvar::ValueBase::Registry().at("test_static_double")==&test_static_double);
  assert(rex::cvar::ValueBase::Registry().at("test_static_string")==&test_static_string);
  assert(rex::cvar::ValueBase::Registry().at("test_static_ranged")==&test_static_ranged);
  assert(rex::cvar::Query<int32_t>("test_static_ranged")==5);
  std::fputs("[CVAR] static registration passed\n",stderr); std::fflush(stderr);

  assert(rex::cvar::DefineFromToml("test_static_bool","true"));
  assert(rex::cvar::Query<bool>("test_static_bool"));
  assert(rex::cvar::ValueBase::Registry().at("test_static_bool")->Type()==rex::cvar::Kind::Boolean);
  assert(rex::cvar::DefineFromToml("test_static_int","42"));
  assert(rex::cvar::Query<int32_t>("test_static_int")==42);
  assert(rex::cvar::ValueBase::Registry().at("test_static_int")->Type()==rex::cvar::Kind::Integer);
  assert(rex::cvar::DefineFromToml("test_static_double","2.75"));
  assert(std::abs(rex::cvar::Query<double>("test_static_double")-2.75)<1e-12);
  assert(rex::cvar::ValueBase::Registry().at("test_static_double")->Type()==rex::cvar::Kind::Floating);
  assert(rex::cvar::DefineFromToml("test_static_string",R"("ready\\path")"));
  assert(rex::cvar::Query<std::string>("test_static_string")=="ready\\path");
  assert(rex::cvar::ValueBase::Registry().at("test_static_string")->Type()==rex::cvar::Kind::String);
  std::fputs("[CVAR] scalar conversion passed\n",stderr); std::fflush(stderr);
  assert(rex::cvar::SetFlagByName("test_static_bool",false));
  assert(!rex::cvar::Query<bool>("test_static_bool"));
  assert(rex::cvar::SetFlagByName("test_static_bool",true));
  assert(rex::cvar::Query<bool>("test_static_bool"));
  assert(rex::cvar::DefineFromToml("test_static_ranged","6"));
  assert(rex::cvar::Query<int32_t>("test_static_ranged")==6);
  assert(!rex::cvar::DefineFromToml("test_static_ranged","1"));
  assert(!rex::cvar::SetFlagByName("test_static_ranged","9"));
  assert(rex::cvar::Query<int32_t>("test_static_ranged")==6);

  assert(rex::cvar::DefineFromToml("hulk_guest_swap_fps_cap","0"));
  assert(rex::cvar::Query<int32_t>("hulk_guest_swap_fps_cap")==0);
  assert(rex::cvar::SetFlagByName("hulk_guest_swap_fps_cap","144"));
  assert(rex::cvar::GetValueByName("hulk_guest_swap_fps_cap")=="144");
  assert(rex::cvar::DefineFromToml("game_data_root",R"("C:\\Hulk\\assets")"));
  assert(rex::cvar::Query<std::string>("game_data_root")=="C:\\Hulk\\assets");
  assert(rex::cvar::SetFlagByName("game_data_root",R"(D:\Hulk)"));
  assert(rex::cvar::GetValueByName("game_data_root")==R"(D:\Hulk)");
  std::fputs("[CVAR] runtime updates passed\n",stderr); std::fflush(stderr);

  {
    rex::cvar::Value<int32_t> transient{"test_transient_value",11};
    assert(rex::cvar::Query<int32_t>("test_transient_value")==11);
    assert(rex::cvar::ValueBase::Registry().at("test_transient_value")==&transient);
  }
  assert(rex::cvar::ValueBase::Registry().find("test_transient_value")==
         rex::cvar::ValueBase::Registry().end());
  std::fputs("[CVAR] dynamic lifetime passed\n",stderr); std::fflush(stderr);

  assert(!rex::cvar::DefineFromToml("bad-array","[1,2]"));
  assert(!rex::cvar::DefineFromToml("bad-table","{ key = 1 }"));
  assert(!rex::cvar::DefineFromToml("bad-float","nan"));
  assert(!rex::cvar::DefineFromToml("bad-bool","truth"));
  assert(!rex::cvar::DefineFromToml("bad-string",R"("unterminated)"));
  assert(!rex::cvar::DefineFromToml("bad key","1"));
  assert(!rex::cvar::DefineFromToml("bad-int","2147483648"));
  std::fputs("[CVAR] validation passed\n",stderr); std::fflush(stderr);
  std::fputs("[CVAR] successful return\n",stderr); std::fflush(stderr);
  return 0;
}
