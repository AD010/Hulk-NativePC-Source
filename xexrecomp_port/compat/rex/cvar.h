#pragma once
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>

namespace rex::cvar {
class ValueBase {
 public:
  explicit ValueBase(std::string name):name_(std::move(name)) { Registry()[name_]=this; }
  ValueBase(const ValueBase& other):name_(other.name_) { Registry()[name_]=this; }
  virtual ~ValueBase()=default;
  virtual std::string ToString() const=0;
  virtual bool FromString(std::string_view)=0;
  const std::string& Name() const noexcept { return name_; }
  static std::unordered_map<std::string,ValueBase*>& Registry() {
    static std::unordered_map<std::string,ValueBase*> values;
    return values;
  }
  static std::recursive_mutex& Lock() { static std::recursive_mutex lock; return lock; }
 private:
  std::string name_;
};

template<class T>
class Value final : public ValueBase {
 public:
  Value(const char* name,T value):ValueBase(name),value_(std::move(value)) {}
  Value(const Value& other):ValueBase(other),value_(other.Get()) {}
  Value& range(double,double) noexcept { return *this; }
  T Get() const { std::lock_guard<std::recursive_mutex> guard(ValueBase::Lock()); return value_; }
  void Set(T value) { std::lock_guard<std::recursive_mutex> guard(ValueBase::Lock()); value_=std::move(value); }
  operator T() const { return Get(); }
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
    else {
      std::string copy(text);
      char* end=nullptr;
      if constexpr(std::is_floating_point_v<T>) {
        const auto parsed=std::strtod(copy.c_str(),&end);
        if(end==copy.c_str()||*end!='\0')return false;
        value=static_cast<T>(parsed);
      } else {
        const auto parsed=std::strtoll(copy.c_str(),&end,10);
        if(end==copy.c_str()||*end!='\0')return false;
        value=static_cast<T>(parsed);
      }
    }
    Set(std::move(value));return true;
  }
 private:
  T value_;
};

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
inline bool SetFlagByName(std::string_view name,bool value) {
  return SetFlagByName(name,value?"true":"false");
}
} // namespace rex::cvar

#define REXCVAR_DEFINE_BOOL(name,def,category,description) \
  inline ::rex::cvar::Value<bool> name{#name,(def)}
#define REXCVAR_DEFINE_INT32(name,def,category,description) \
  inline ::rex::cvar::Value<int32_t> name = ::rex::cvar::Value<int32_t>{#name,(def)}
#define REXCVAR_DEFINE_DOUBLE(name,def,category,description) \
  inline ::rex::cvar::Value<double> name{#name,(def)}
#define REXCVAR_DEFINE_STRING(name,def,category,description) \
  inline ::rex::cvar::Value<std::string> name{#name,(def)}
#define REXCVAR_GET(name) ((name).Get())
#define REXCVAR_SET(name,value) ((name).Set((value)))
