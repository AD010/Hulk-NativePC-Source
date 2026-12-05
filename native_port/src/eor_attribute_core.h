#pragma once
#include <cstdint>
#include <string_view>

namespace hulk::eor::attributes {
// Recovered EAttribute core, not the original packed 32-bit object ABI.
// PC 005FD830 / USA 826B21C0: initial reference count 1, observer head null.
// The native observer link represents the original object +4 link and
// vtable +8 notification. Caller owns link storage and its lifetime.
class AttributeCore;
struct ObserverLink {
  ObserverLink* next=nullptr;
  void (*notify)(ObserverLink&,AttributeCore&) noexcept=nullptr;
};
class AttributeCore {
 public:
  // Static native equivalent of original vslots 10 and 11. Not virtual dispatch.
  static constexpr std::string_view StaticTypeName() noexcept {return "<error>";}
  static constexpr char StaticTypeCode() noexcept {return '?';}
  AttributeCore()=default;
  AttributeCore(const AttributeCore&)=delete;
  AttributeCore& operator=(const AttributeCore&)=delete;
  uint32_t References() const noexcept {return references_;}
  // PC 005FD8C0 / USA 826B2028: decrement, invoke original destroy
  // slot exactly when the count reaches zero. Native caller owns destroy.
  template<class Destroy> void Release(Destroy destroy) noexcept {
    if(--references_==0u)destroy(*this);
  }
  ObserverLink* ObserverHead() const noexcept {return observers_;}
  // USA 826B2080 / 826B2058: replace or transfer the entire chain.
  void SetObserverHead(ObserverLink* head) noexcept {observers_=head;}
  ObserverLink* TakeObserverHead() noexcept {
    auto* head=observers_;observers_=nullptr;return head;
  }
  // PC 005FD900 / USA 826B2088: unlink one member, clear its next;
  // a missing member leaves the chain and the supplied link unchanged.
  // Original contract requires a non-null link and an acyclic chain.
  void RemoveObserver(ObserverLink& observer) noexcept {
    auto** edge=&observers_;
    while(*edge && *edge!=&observer)edge=&(*edge)->next;
    if(*edge){*edge=observer.next;observer.next=nullptr;}
  }
  // PC 005FD8D0 / USA 821B21B8 (via 826B2050): snapshot the next
  // link BEFORE invoking the callback, permitting removal of the current
  // observer. Callers must keep the saved successor alive. No new
  // threading, ownership, deduplication, or event suppression policy.
  void Notify() noexcept {
    for(auto* node=observers_;node;){
      auto* next=node->next;
      node->notify(*node,*this);
      node=next;
    }
  }
 protected:
  ~AttributeCore()=default;
 private:
  uint32_t references_=1;
  ObserverLink* observers_=nullptr;
};
// PC 005FE040/005FE4F0 / USA 826B2D38/826B3268.
// Assign only the scalar value, not the reference count or observer list.
// Float uses raw binary32 payload; signalling-NaN/FP exception behavior
// of the original x87/PPC copies is outside this recovered value contract.
class IntValue final : public AttributeCore {
 public:
  // Static native equivalent of original vslots 10 and 11. Not virtual dispatch.
  static constexpr std::string_view StaticTypeName() noexcept {return "int";}
  static constexpr char StaticTypeCode() noexcept {return 'i';}
  uint32_t Bits() const noexcept {return bits_;}
  bool Truth() const noexcept {return bits_!=0u;}
  void AssignBits(uint32_t bits) noexcept {bits_=bits;Notify();}
  void Assign(const IntValue& source) noexcept {AssignBits(source.bits_);}
 private:uint32_t bits_=0;
};
class FloatValue final : public AttributeCore {
 public:
  // Static native equivalent of original vslots 10 and 11. Not virtual dispatch.
  static constexpr std::string_view StaticTypeName() noexcept {return "float";}
  static constexpr char StaticTypeCode() noexcept {return 'f';}
  uint32_t Bits() const noexcept {return bits_;}
  // PC 005FE020 / USA 826B2D10: ordered zero false, nonzero true,
  // including unordered NaNs. Both signs of zero compare equal. Host
  // FTZ/DAZ flags cannot affect this logical binary32 implementation;
  // original alternate FP modes and exception flags are not reproduced.
  bool Truth() const noexcept {return (bits_&0x7fffffffu)!=0u;}
  void AssignBits(uint32_t bits) noexcept {bits_=bits;Notify();}
  void Assign(const FloatValue& source) noexcept {AssignBits(source.bits_);}
 private:uint32_t bits_=0;
};
// ASCII comparisons in PC C-locale 0064E20E and USA 8273D250.
// Original input is a NUL-terminated byte string. Treat a bounded view
// ending at its first NUL identically, without reading beyond the view.
inline constexpr bool EqualAsciiName(std::string_view a,std::string_view b) noexcept {
  const auto fold=[](unsigned char x){return x>='A'&&x<='Z'?unsigned(x)+32u:unsigned(x);};
  const auto end=a.find('\0');if(end!=std::string_view::npos)a=a.substr(0,end);
  if(a.size()!=b.size())return false;
  for(std::size_t i=0;i<a.size();++i)if(fold(static_cast<unsigned char>(a[i]))!=fold(static_cast<unsigned char>(b[i])))return false;
  return true;
}
class BoolValue final : public AttributeCore {
 public:
  // Static native equivalent of original vslots 10 and 11. Not virtual dispatch.
  static constexpr std::string_view StaticTypeName() noexcept {return "bool";}
  static constexpr char StaticTypeCode() noexcept {return 'b';}
  // Original getter returns the raw byte, not a canonicalized bool.
  // PC 0045D960 / USA 826B36D0; copy PC 005FE8C0 / USA 826B36D8.
  uint8_t Raw() const noexcept {return value_;}
  bool Truth() const noexcept {return value_!=0u;}
  std::string_view Text() const noexcept {return value_?"true":"false";}
  void AssignRaw(uint8_t value) noexcept {value_=value;Notify();}
  void Assign(const BoolValue& source) noexcept {AssignRaw(source.value_);}
  // PC 005FE8E0 / USA 826B36E8: accept only true/false, case-insensitive.
  // Valid equal-value assignment still notifies; failed parse does not.
  bool Parse(std::string_view text) noexcept {
    if(EqualAsciiName(text,"true")){AssignRaw(1);return true;}
    if(EqualAsciiName(text,"false")){AssignRaw(0);return true;}
    return false;
  }
 private:uint8_t value_=0;
};
} // namespace hulk::eor::attributes
