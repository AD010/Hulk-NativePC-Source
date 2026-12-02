#pragma once

namespace hulkpc {
// Caller serializes ownership, and supplies nonthrowing page and CAS operations.
// Reserve the ownership record before making a writable slot or publishing a
// hook. A failed allocation or CAS must not strand an untracked replacement.
template<class Fn,class Map,class Protect,class Exchange,class Restore>
bool InstallOwnedVtableSlot(void** slot,Fn hook,Fn& original,Map& owned,
                            Protect protect,Exchange exchange,Restore restore) {
  if(!slot || !hook)return false;
  const auto current=*slot;
  const auto target=reinterpret_cast<void*>(hook);
  const auto entry=owned.find(slot);
  if(current==target)
    return entry!=owned.end() && original &&
           entry->second==reinterpret_cast<void*>(original);
  if(!current || entry!=owned.end() ||
     (original && current!=reinterpret_cast<void*>(original)))return false;
  try {
    if(!owned.emplace(slot,current).second)return false;
  } catch(...) {return false;}
  if(!protect()) {owned.erase(slot);return false;}
  bool success=false;
  if(*slot==current) {
    const bool first=!original;
    if(first)original=reinterpret_cast<Fn>(current);
    success=exchange(target,current)==current;
    if(!success && first)original=nullptr;
  }
  restore();
  if(!success)owned.erase(slot);
  return success;
}
}
