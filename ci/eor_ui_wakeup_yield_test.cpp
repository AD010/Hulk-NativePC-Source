#include <cassert>
#include <deque>
#include <functional>
#include <mutex>
#include <utility>
#include <cstddef>
struct Context {
  std::mutex pending_functions_mutex_;
  std::deque<std::function<void()>> pending_functions_;
  bool pending_functions_accepted_=true;
  std::size_t wakes=0;
  bool Add(std::function<void()> f) {
    std::lock_guard<std::mutex> lock(pending_functions_mutex_);
    if(!pending_functions_accepted_)return false;
    pending_functions_.emplace_back(std::move(f));++wakes;return true;
  }
  void ExecutePendingFunctionsFromUIThread(bool is_final, bool one_only) {
    std::unique_lock<std::mutex> pending_functions_lock(pending_functions_mutex_);
    while (!pending_functions_.empty()) {
      std::function<void()> function = std::move(pending_functions_.front());
      pending_functions_.pop_front();
      pending_functions_lock.unlock();
      function();
      pending_functions_lock.lock();
      if (one_only && !is_final) break;
    }
    if (is_final) pending_functions_accepted_ = false;
  }
};
int main() {
  Context c; unsigned ran=0,events=0;
  std::function<void()> draw;
  draw=[&]{++ran; if(ran<100000u)assert(c.Add(draw));};
  assert(c.Add(draw));
  while(c.wakes) {
    --c.wakes;
    ++events; // platform event pump gets control on each wake
    c.ExecutePendingFunctionsFromUIThread(false,true);
    assert(ran==events);
  }
  assert(ran==100000u&&c.pending_functions_.empty());
  assert(c.Add([&]{++ran; assert(c.Add([&]{++ran;}));}));
  c.ExecutePendingFunctionsFromUIThread(true,false);
  assert(ran==100002u && c.pending_functions_.empty() && !c.Add([]{}));
  Context nested;unsigned n=0;
  assert(nested.Add([&]{++n; nested.ExecutePendingFunctionsFromUIThread(false,false); }));
  assert(nested.Add([&]{++n;}));
  nested.ExecutePendingFunctionsFromUIThread(false,true);
  assert(n==2&&nested.pending_functions_.empty());
}
