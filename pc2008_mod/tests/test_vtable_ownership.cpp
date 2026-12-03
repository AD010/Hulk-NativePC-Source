#include "../src/VtableOwnership.h"
#include <cassert>
#include <new>
#include <unordered_map>
using Fn=void(*)();
// Distinct observable bodies prevent Release /OPT:ICF from merging the
// synthetic game, hook and foreign functions into the same address.
static volatile unsigned witness=0;
void Game(){witness=1;}
void Hook(){witness=2;}
void Foreign(){witness=3;}
using Slots=std::unordered_map<void**,void*>;
struct FailingSlots:Slots {
  std::pair<iterator,bool> emplace(void**,void*) {throw std::bad_alloc();}
};
int main(){
  auto game=reinterpret_cast<void*>(&Game),hook=reinterpret_cast<void*>(&Hook);
  auto foreign=reinterpret_cast<void*>(&Foreign);
  assert(game!=hook && game!=foreign && hook!=foreign);
  void* slot=game;
  Fn original=nullptr;
  Slots owners;
  unsigned protects=0,restores=0,exchanges=0;
  bool allowProtect=true,loseRace=false;
  auto protect=[&]{++protects;assert(owners.count(&slot));return allowProtect;};
  auto exchange=[&](void* replacement,void* expected){
    ++exchanges;assert(owners.count(&slot));assert(original==&Game);
    if(loseRace)slot=foreign;
    auto previous=slot;if(previous==expected)slot=replacement;return previous;
  };
  auto restore=[&]{++restores;};
  auto run=[&]{return hulkpc::InstallOwnedVtableSlot(&slot,&Hook,original,owners,protect,exchange,restore);};
  FailingSlots failing;
  assert(!hulkpc::InstallOwnedVtableSlot(&slot,&Hook,original,failing,protect,exchange,restore));
  assert(slot==game && !original && !protects && failing.empty());
  allowProtect=false;assert(!run());
  assert(slot==game && !original && owners.empty() && protects==1 && !restores);
  allowProtect=true;loseRace=true;assert(!run());
  assert(slot==foreign && !original && owners.empty() && restores==1 && exchanges==1);
  slot=game;loseRace=false;assert(run());
  assert(slot==hook && original==&Game && owners.at(&slot)==game);
  assert(run() && protects==3 && restores==2 && exchanges==2);
  slot=foreign;assert(!run());
  assert(slot==foreign && original==&Game && protects==3);
  owners.clear();slot=hook;assert(!run());
  slot=foreign;assert(!run());
  assert(protects==3 && restores==2 && exchanges==2 && owners.empty());
  slot=game;assert(run());
  assert(owners.at(&slot)==game && slot==hook && original==&Game);
}
