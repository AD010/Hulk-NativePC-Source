#pragma once
#include <chrono>
#include <future>
#include <memory>
#include <optional>
#include <utility>

namespace hulk::eor::audio {
// One bounded asynchronous decode. Ownership of the archive generation
// stays with the job until it returns; invalidation never waits for I/O.
template<class Owner,class Key,class Wave>
class NativeWaveDecodeJob {
 public:
  struct Result {std::shared_ptr<const Owner> owner;Key key;Wave wave;};
  template<class Decode>
  bool Request(std::shared_ptr<const Owner> owner,Key key,Decode decode) {
    if(!owner||future_.valid())return false;
    future_=std::async(std::launch::async,
        [owner=std::move(owner),key,decode=std::move(decode)]() mutable -> Result {
          Wave wave{};
          try {wave=decode(*owner,key);}catch(...){}
          return {std::move(owner),key,std::move(wave)};
        });
    return true;
  }
  std::optional<Result> Poll() {
    if(!future_.valid() || future_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)
      return {};
    return future_.get();
  }
 private:
  std::future<Result> future_;
};
}
