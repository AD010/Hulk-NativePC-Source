#pragma once
#include <charconv>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>

namespace rex::cvar {
enum class Kind : uint8_t { Boolean, Integer, Floating, String };
class ValueBase {
 public:
  explicit ValueBase(std::string name):name_(std::move(name)) {}
  ValueBase(const ValueBase&)=delete;
  ValueBase& operator=(const ValueBase&)=delete;
  virtual ~ValueBase() { Unregister(); }
  virtual std::string ToString() const=0;
  virtual bool FromString(std::string_view)=0;
  virtual Kind Type() const noexcept=0;
  virtual bool SetRange(double,double) noexcept { return false; }
  const std::string& Name() const noexcept { return name_; }
  void Register() {
    std::lock_guard<std::recursive_mutex> guard(Lock());
    Registry().insert_or_assign(name_,this);
    // A chained .range() registrar may run before an inline CVar's dynamic
    // initialization in another translation unit. Apply metadata only after
    // the derived Value object has completed member initialization.
    auto& pending=PendingRanges();
    const auto it=pending.find(name_);
    if(it!=pending.end()&&SetRange(it->second.first,it->second.second))
      pending.erase(it);
  }
  static void SetRangeByName(const char* name,double minimum,double maximum) noexcept {
    if(!name||!std::isfinite(minimum)||!std::isfinite(maximum)||minimum>maximum)return;
    try {
      std::lock_guard<std::recursive_mutex> guard(Lock());
      const std::string key(name);
      const auto it=Registry().find(key);
      if(it!=Registry().end()) {
        (void)it->second->SetRange(minimum,maximum);
        return;
      }
      PendingRanges().insert_or_assign(key,std::make_pair(minimum,maximum));
    } catch(...) {}
  }
  void Unregister() noexcept {
    try {
      std::lock_guard<std::recursive_mutex> guard(Lock());
      auto& values=Registry();
      const auto it=values.find(name_);
      if(it!=values.end()&&it->second==this)values.erase(it);
    } catch(...) {}
  }
  // Inline CVar objects live in unrelated translation units. Keep the
  // registry and lock alive until process teardown so their destructors can
  // never run before a CVar global destructor in another translation unit.
  static std::unordered_map<std::string,ValueBase*>& Registry() {
    static auto* values = new std::unordered_map<std::string,ValueBase*>();
    return *values;
  }
  static std::recursive_mutex& Lock() {
    static auto* lock = new std::recursive_mutex();
    return *lock;
  }
  static std::unordered_map<std::string,std::pair<double,double>>& PendingRanges() {
    static auto* ranges =
        new std::unordered_map<std::string,std::pair<double,double>>();
    return *ranges;
  }
 private:
  std::string name_;
};

template<class T>
class Value final : public ValueBase {
 public:
  Value(const char* name,T value):ValueBase(name),value_(std::move(value)) { Register(); }
  Value(const Value&)=delete;
  Value& operator=(const Value&)=delete;
  Value& range(double minimum,double maximum) noexcept {
    (void)SetRange(minimum,maximum);
    return *this;
  }
  bool SetRange(double minimum,double maximum) noexcept override {
    if constexpr(std::is_arithmetic_v<T> && !std::is_same_v<T,bool>) {
      if(!std::isfinite(minimum)||!std::isfinite(maximum)||minimum>maximum)return false;
      // Registrar metadata is applied during static initialization, before
      // the CVar can be read or changed by runtime threads. Do not enter the
      // process registry mutex from a global constructor on Windows.
      minimum_=minimum;maximum_=maximum;has_range_=true;
      return true;
    }
    return false;
  }
  T Get() const { std::lock_guard<std::recursive_mutex> guard(ValueBase::Lock()); return value_; }
  void Set(T value) { std::lock_guard<std::recursive_mutex> guard(ValueBase::Lock()); value_=std::move(value); }
  operator T() const { return Get(); }
  Kind Type() const noexcept override {
    if constexpr(std::is_same_v<T,bool>) return Kind::Boolean;
    else if constexpr(std::is_same_v<T,std::string>) return Kind::String;
    else if constexpr(std::is_floating_point_v<T>) return Kind::Floating;
    else return Kind::Integer;
  }
  std::string ToString() const override {
    const auto value=Get();
    if constexpr(std::is_same_v<T,bool>) return value?"true":"false";
    else if constexpr(std::is_same_v<T,std::string>) return value;
    else return std::to_string(value);
  }
  bool FromString(std::string_view text) override {
    T value{};
    if constexpr(std::is_same_v<T,bool>) {
      if(text=="true"||text=="1"||text=="yes") value=true;
      else if(text=="false"||text=="0"||text=="no") value=false;
      else return false;
    } else if constexpr(std::is_same_v<T,std::string>) value=std::string(text);
    else if constexpr(std::is_floating_point_v<T>) {
      if(text.empty())return false;
      std::string copy(text);
      char* end=nullptr;
      const double parsed=std::strtod(copy.c_str(),&end);
      if(end==copy.c_str()||*end!='\0'||!std::isfinite(parsed))return false;
      value=static_cast<T>(parsed);
      if(!std::isfinite(value))return false;
    } else {
      const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value,10);
      if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size())return false;
    }
    if(!InRange(value))return false;
    Set(std::move(value));return true;
  }
 private:
  bool InRange(const T& value) const noexcept {
    if constexpr(std::is_arithmetic_v<T> && !std::is_same_v<T,bool>) {
      std::lock_guard<std::recursive_mutex> guard(ValueBase::Lock());
      if(!has_range_)return true;
      const long double number=static_cast<long double>(value);
      return number>=minimum_&&number<=maximum_;
    }
    return true;
  }
  T value_;
  bool has_range_=false;
  double minimum_=0.0,maximum_=0.0;
};

// The original ReX CVar API chains metadata methods after DEFINE. Store the
// name rather than a ValueBase reference: an inline Value in another
// translation unit may not have completed dynamic initialization yet.
class FlagRegistrar final {
 public:
  explicit FlagRegistrar(const char* name) noexcept : name_(name) {}
  FlagRegistrar(const FlagRegistrar&)=delete;
  FlagRegistrar& operator=(const FlagRegistrar&)=delete;
  FlagRegistrar(FlagRegistrar&& other) noexcept : name_(std::exchange(other.name_,nullptr)) {}
  FlagRegistrar& operator=(FlagRegistrar&&)=delete;
  FlagRegistrar range(double minimum,double maximum) && noexcept {
    if(name_)ValueBase::SetRangeByName(name_,minimum,maximum);
    return std::move(*this);
  }
 private:
  const char* name_;
};

inline std::unordered_map<std::string,std::unique_ptr<ValueBase>>& DynamicValues() {
  // Dynamic CVar ownership also spans the process lifetime. Avoid static
  // destruction order between this owner and inline CVar globals.
  static auto* values =
      new std::unordered_map<std::string,std::unique_ptr<ValueBase>>();
  return *values;
}
inline bool ValidName(std::string_view name) noexcept {
  if(name.empty()||name.size()>128u)return false;
  for(const unsigned char c:name)
    if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||
         (c>='0'&&c<='9')||c=='_'||c=='-'))return false;
  return true;
}
inline bool DecodeTomlString(std::string_view raw,std::string& out) {
  if(raw.size()<2u||raw.size()>4096u||raw.front()!='"'||raw.back()!='"')return false;
  out.clear();
  for(size_t i=1;i+1<raw.size();++i) {
    const char c=raw[i];
    if(c=='"')return false;
    if(c=='\\') {
      if(++i+1>=raw.size())return false;
      switch(raw[i]) {
        case '"':out.push_back('"');break;
        case '\\':out.push_back('\\');break;
        case 'b':out.push_back('\b');break;
        case 'f':out.push_back('\f');break;
        case 'n':out.push_back('\n');break;
        case 'r':out.push_back('\r');break;
        case 't':out.push_back('\t');break;
        default:return false;
      }
    } else {
      const unsigned char u=static_cast<unsigned char>(c);
      if(u<0x20u)return false;
      out.push_back(c);
    }
  }
  return true;
}
inline bool DefineFromToml(std::string_view name,std::string_view raw) {
  if(!ValidName(name)||raw.empty()||raw.size()>4096u)return false;
  std::lock_guard<std::recursive_mutex> guard(ValueBase::Lock());
  auto& registry=ValueBase::Registry();
  const auto existing=registry.find(std::string(name));
  if(raw=="true"||raw=="false") {
    if(existing!=registry.end())return existing->second->FromString(raw);
    auto value=std::make_unique<Value<bool>>(std::string(name).c_str(),raw=="true");
    const auto [it,inserted]=DynamicValues().emplace(std::string(name),std::move(value));
    (void)it;
    return inserted;
  }
  if(raw.front()=='"') {
    std::string decoded;
    if(!DecodeTomlString(raw,decoded))return false;
    if(existing!=registry.end())return existing->second->FromString(decoded);
    auto value=std::make_unique<Value<std::string>>(std::string(name).c_str(),std::move(decoded));
    const auto [it,inserted]=DynamicValues().emplace(std::string(name),std::move(value));
    (void)it;
    return inserted;
  }
  if(raw.find_first_of(".eE")!=std::string_view::npos) {
    double number=0.0;
    const auto parsed=std::from_chars(raw.data(),raw.data()+raw.size(),number,
                                     std::chars_format::general);
    if(parsed.ec!=std::errc{}||parsed.ptr!=raw.data()+raw.size()||
       !std::isfinite(number))return false;
    if(existing!=registry.end())return existing->second->FromString(raw);
    auto value=std::make_unique<Value<double>>(std::string(name).c_str(),number);
    const auto [it,inserted]=DynamicValues().emplace(std::string(name),std::move(value));
    (void)it;
    return inserted;
  }
  int32_t number=0;
  const auto parsed=std::from_chars(raw.data(),raw.data()+raw.size(),number,10);
  if(parsed.ec!=std::errc{}||parsed.ptr!=raw.data()+raw.size())return false;
  if(existing!=registry.end())return existing->second->FromString(raw);
  auto value=std::make_unique<Value<int32_t>>(std::string(name).c_str(),number);
  const auto [it,inserted]=DynamicValues().emplace(std::string(name),std::move(value));
  (void)it;
  return inserted;
}

template<class T>
T Query(std::string_view name) {
  std::lock_guard<std::recursive_mutex> guard(ValueBase::Lock());
  auto& values=ValueBase::Registry();
  const auto it=values.find(std::string(name));
  if(it!=values.end())
    if(auto* value=dynamic_cast<Value<T>*>(it->second)) return value->Get();
  if constexpr(std::is_same_v<T,double>)
    if(name=="hulk_city_lod_multiplier") return 1.0;
  if constexpr(std::is_same_v<T,bool>)
    if(name=="vsync") return true;
  return T{};
}
inline std::string GetValueByName(std::string_view name) {
  std::lock_guard<std::recursive_mutex> guard(ValueBase::Lock());
  const auto it=ValueBase::Registry().find(std::string(name));
  return it==ValueBase::Registry().end()?std::string{}:it->second->ToString();
}
inline bool GetFlagByName(std::string_view name) { return Query<bool>(name); }
inline bool SetFlagByName(std::string_view name,std::string_view value) {
  std::lock_guard<std::recursive_mutex> guard(ValueBase::Lock());
  const auto it=ValueBase::Registry().find(std::string(name));
  return it!=ValueBase::Registry().end()&&it->second->FromString(value);
}
inline bool SetFlagByName(std::string_view name,const char* value) {
  return value && SetFlagByName(name,std::string_view(value));
}
inline bool SetFlagByName(std::string_view name,bool value) {
  return SetFlagByName(name,std::string_view(value?"true":"false"));
}
} // namespace rex::cvar

#define REXCVAR_DEFINE_BOOL(name,def,category,description) \
  inline ::rex::cvar::Value<bool> name{#name,(def)}; \
  static auto _cvar_reg_##name = ::rex::cvar::FlagRegistrar{#name}
#define REXCVAR_DEFINE_INT32(name,def,category,description) \
  inline ::rex::cvar::Value<int32_t> name{#name,(def)}; \
  static auto _cvar_reg_##name = ::rex::cvar::FlagRegistrar{#name}
#define REXCVAR_DEFINE_DOUBLE(name,def,category,description) \
  inline ::rex::cvar::Value<double> name{#name,(def)}; \
  static auto _cvar_reg_##name = ::rex::cvar::FlagRegistrar{#name}
#define REXCVAR_DEFINE_STRING(name,def,category,description) \
  inline ::rex::cvar::Value<std::string> name{#name,(def)}; \
  static auto _cvar_reg_##name = ::rex::cvar::FlagRegistrar{#name}
#define REXCVAR_GET(name) ((name).Get())
#define REXCVAR_SET(name,value) ((name).Set((value)))
