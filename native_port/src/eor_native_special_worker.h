#pragma once
#include "eor_native_special_request_admission.h"
#include <array>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <thread>

namespace hulk::eor::source_fields {
// Native-only transport for a borrowed source-width ring. All calls run
// under the worker gate; the condition variable supplies blocking admission
// and wakeup. The recovered ring operations consume these exact credits
// without waiting while holding the gate. This is not an OS HANDLE table.
template<class Ops> class NativeSpecialRingTransport {
  using U=std::uint32_t;
  Ops& ops_; U limits_[2]{}, credits_[2]{}; bool live_[2]{};
 public:
  explicit NativeSpecialRingTransport(Ops& ops):ops_(ops){}
  U ReadWord(U a){return ops_.ReadWord(a);} void WriteWord(U a,U v){ops_.WriteWord(a,v);}
  U ReadByte(U a){return ops_.ReadByte(a);} void WriteByte(U a,U v){ops_.WriteByte(a,v);}
  void LockOriginalDisposalTicket(U a,U t){ops_.LockOriginalDisposalTicket(a,t);}
  void UnlockOriginalDisposalTicket(U a){ops_.UnlockOriginalDisposalTicket(a);}
  U CallOriginalDisposalTaggedAllocate(U){return 0u;} // borrowed only
  void CallOriginalDisposalTaggedFree(U p){if(p)std::terminate();}
  U CallOriginalDisposalCreateSemaphore(U,U initial,U maximum,U){
    if(!maximum||initial>maximum)return 0u;
    for(U i=0;i<2u;++i)if(!live_[i]){live_[i]=true;limits_[i]=maximum;credits_[i]=initial;return i+1u;}
    return 0u;
  }
  U CallOriginalDisposalSemaphoreWait(U h,U timeout,U){
    if(!h||h>2u||!live_[h-1u]||timeout)std::terminate();
    if(!credits_[h-1u])return 258u;
    --credits_[h-1u];return 0u;
  }
  U CallOriginalDisposalSemaphoreSignal(U h,U n,U){
    if(!h||h>2u||!live_[h-1u]||n!=1u||credits_[h-1u]>=limits_[h-1u])std::terminate();
    ++credits_[h-1u];return 1u;
  }
  void CallOriginalDisposalCloseHandle(U h){if(!h||h>2u||!live_[h-1u])std::terminate();live_[h-1u]=false;}
};
struct NativeSpecialWorkerResult { NativeSpecialAdmission admission; std::uint32_t resource; };
struct NativeDisposalCallResult { NativeSpecialAdmission admission; std::uint32_t value; };
struct NativeDisposalTicket { NativeSpecialAdmission admission; std::uint64_t token; };
enum class NativeDisposalTicketState { Invalid, Pending, Complete };
struct NativeDisposalTicketResult { NativeDisposalTicketState state; std::uint32_t value; };
// Native lane for all eight opcodes; 2 is a private drain/join marker.
// Native opcode 1 is a retained FIFO marker, not an original semaphore.
// Caller provides an unused manager/ring, valid borrowed storage (4*capacity
// bytes), initialized resource owner and allocator. No external backing access,
// stream mutation or reentrant callbacks while running. Callbacks/allocator
// must be nonthrowing, except construction of the host thread itself. Caller
// owns resource lifetimes and must join producers before destroying this object.
// A single gate intentionally serializes all source memory and heap operations.
// Synchronous publication happens inside the worker before the next dequeue,
// not on the waiting producer (native policy preventing duplicate loads).
template<class Ops,class Load> class NativeSpecialWorker {
  using U=std::uint32_t;
  Ops& ops_; Load load_; U service_,scratch_,storage_,capacity_;
  NativeSpecialRingTransport<Ops> ring_;
  std::mutex gate_,lifecycle_;std::condition_variable cv_;std::thread thread_;
  bool running_=false,closing_=false,started_=false,retired_=false;U waiters_=0,stop_cmd_=0;
  bool manager_retired_=false;
  std::array<std::uint64_t,256> tickets_{};
  std::uint64_t serial_=0;
  bool tickets_initialized_=false;
  inline static thread_local const NativeSpecialWorker* active_=nullptr;
  U Queue() const{return service_+3212u;}
  void Run(){
    active_=this;std::unique_lock lock(gate_);
    ops_.WriteWord(service_+12u,ops_.CallOriginalThreadCurrentId());ops_.WriteByte(service_+84u,1u);started_=true;cv_.notify_all();
    for(;;){
      cv_.wait(lock,[&]{return ops_.ReadWord(Queue()+28u)!=0u;});
      if(!DequeueOriginalDisposalRing(Queue(),scratch_,0u,ring_))std::terminate();
      const auto cmd=ops_.ReadWord(scratch_),opcode=ops_.ReadWord(cmd);
      if(opcode==2u){
        // Only Stop can enqueue this preallocated terminal marker. It is
        // necessarily last, because admission is closed before insertion.
        if(!closing_||cmd!=stop_cmd_||ops_.ReadWord(Queue()+28u))std::terminate();
        ops_.ReleaseVmValue(cmd,36u,36u);stop_cmd_=0u;
        ops_.WriteByte(service_+84u,0u);cv_.notify_all();break;
      }
      if(opcode==3u)(void)CompleteNativeSpecialRequestAndPublish(cmd,ops_,load_);
      else if(opcode==1u)ops_.WriteWord(cmd+8u,1u);
      else if(opcode==4u||opcode==5u){
        if constexpr(requires(Ops& o,U v){o.CallOriginalDisposalPrepare(v,v,v,v);o.CallOriginalDisposalExecute(v,v,v,v);}){
          const bool retained=ops_.ReadByte(cmd+24u)!=0u;
          ExecuteOriginalDisposalInvokeCommand(service_+4u,cmd,opcode,ops_);
          if(retained)ops_.WriteWord(cmd+8u,1u);
        }else std::terminate();
      }else if(opcode==6u){
        if constexpr(requires(Ops& o,U v){o.CallOriginalDisposalResolve(v,v);o.CallOriginalDisposalResolved(v);}){
          ExecuteOriginalDisposalResolveCommand(service_+4u,cmd,ops_,[&](U p,U type){return ops_.CallOriginalDisposalResolve(p,type);},[&](U r){ops_.CallOriginalDisposalResolved(r);});
        }else std::terminate();
      }else if(opcode==7u){
        if constexpr(requires(Ops& o,U v){o.CallOriginalDisposalDelete(v,v);o.CallOriginalDisposalDestructor(v,v,v);}){
          (void)ExecuteOriginalDisposalTicketCommand(service_,cmd,ops_);
        }else std::terminate();
      }else if(opcode==8u){
        if constexpr(requires(Ops& o,U v){o.CallOriginalDisposalFunction(v,v);}){
          const bool retained=ops_.ReadByte(cmd+24u)!=0u;
          ExecuteOriginalDisposalFunctionCommand(cmd,ops_);
          if(retained)ops_.WriteWord(cmd+8u,1u);
        }else std::terminate();
      }else std::terminate();
      cv_.notify_all();
      // Give waiting producers a chance to acquire the gate between commands.
      lock.unlock();std::this_thread::yield();lock.lock();
    }
    active_=nullptr;
  }
  bool Reserve(U owner,U key){
    ops_.LockOriginalDisposalTicket(owner+4u,0xffffffffu);
    auto n=FindOriginalDisposalResourceNode(owner+40u,key,ops_);bool ok=false;
    if(n){auto count=ops_.ReadWord(n+24u);if(count&&count!=0xffffffffu){ops_.WriteWord(n+24u,count+1u);ok=true;}}
    else{OriginalOwnerRegistryStorage<Ops> tree(ops_);ok=tree.InsertRegistryEntry(owner+40u,key,1u,0u)!=0u;}
    ops_.UnlockOriginalDisposalTicket(owner+4u);return ok;
  }
 public:
  NativeSpecialWorker(Ops& ops,Load load,U service,U scratch,U storage,U capacity):ops_(ops),load_(load),service_(service),scratch_(scratch),storage_(storage),capacity_(capacity),ring_(ops){}
  NativeSpecialWorker(const NativeSpecialWorker&)=delete;NativeSpecialWorker& operator=(const NativeSpecialWorker&)=delete;
  ~NativeSpecialWorker(){
    if(active_==this)std::terminate();
    (void)Stop();
    for(U i=0;i<256u;++i)if(tickets_[i])ReleaseOriginalDisposalTicketNative(service_,i,ops_);
  }
  bool Start(){
    if(active_==this)return false;
    std::lock_guard life(lifecycle_);std::unique_lock lock(gate_);
    if(running_||retired_||!storage_||!capacity_||capacity_>0x7fffffffu/4u)return false;
    // Reserve the terminal marker before starting: shutdown must work
    // even if every subsequent heap allocation fails.
    stop_cmd_=ops_.AllocateVmValue(36u,36u);if(!stop_cmd_)return false;
    ops_.WriteWord(stop_cmd_,2u);
    if(!InitializeOriginalDisposalRing(Queue(),capacity_,storage_,ring_)){
      ops_.ReleaseVmValue(stop_cmd_,36u,36u);stop_cmd_=0u;return false;
    }
    try{thread_=std::thread([this]{Run();});}catch(...){DestroyOriginalDisposalRing(Queue(),ring_);ops_.ReleaseVmValue(stop_cmd_,36u,36u);stop_cmd_=0u;return false;}
    cv_.wait(lock,[&]{return started_;});running_=true;return true;
  }
 private:
  template<bool ExclusiveArchiveMutation,class Open> NativeSpecialWorkerResult SubmitImpl(U owner,U key,U prepare,U count,bool blocking,Open open){
    if(active_==this||owner!=0x82e68584u)return {NativeSpecialAdmission::Invalid,0u};
    std::unique_lock lock(gate_);
    cv_.wait(lock,[&]{return !running_||closing_||(ExclusiveArchiveMutation?ops_.ReadWord(Queue()+28u)==0u:ops_.ReadWord(Queue()+28u)<capacity_);});
    if(!running_||closing_)return {NativeSpecialAdmission::QueueRejected,0u};
    if(!Reserve(owner,key))return {NativeSpecialAdmission::AllocationFailed,0u};
    auto sub=SubmitNativeSpecialRequest(service_,owner,key,prepare,count,blocking?1u:0u,ops_,open,[&](auto q,auto cmd,auto){return EnqueueOriginalDisposalRing(q,cmd,0u,ring_);});
    if(sub.status!=NativeSpecialAdmission::Queued)return {sub.status,0u};
    cv_.notify_all();if(!blocking)return {sub.status,0u};
    ++waiters_;const auto cmd=sub.retained_command;
    cv_.wait(lock,[&]{return ops_.ReadWord(cmd+28u)==0u;});
    const auto resource=ops_.ReadWord(cmd+32u);ops_.ReleaseVmValue(cmd,36u,36u);--waiters_;cv_.notify_all();return {sub.status,resource};
  }
  // Native commands have an explicit completion word at +8, initialized
  // before admission. A retained command cannot be freed by the consumer.
  template<class Fill> NativeDisposalCallResult SubmitCall(U opcode,bool blocking,Fill fill){
    if(active_==this)return {NativeSpecialAdmission::Invalid,0u};
    std::unique_lock lock(gate_);
    cv_.wait(lock,[&]{return !running_||closing_||ops_.ReadWord(Queue()+28u)<capacity_;});
    if(!running_||closing_)return {NativeSpecialAdmission::QueueRejected,0u};
    const auto cmd=ops_.AllocateVmValue(36u,36u);
    if(!cmd)return {NativeSpecialAdmission::AllocationFailed,0u};
    ops_.WriteWord(cmd,opcode);ops_.WriteWord(cmd+4u,0u);ops_.WriteWord(cmd+8u,0u);ops_.WriteWord(cmd+12u,0xffffffffu);
    ops_.WriteWord(cmd+16u,0u);ops_.WriteWord(cmd+20u,0u);ops_.WriteByte(cmd+24u,blocking?1u:0u);ops_.WriteWord(cmd+28u,0u);ops_.WriteWord(cmd+32u,0u);
    fill(cmd);
    if(!EnqueueOriginalDisposalRing(Queue(),cmd,0u,ring_)){ops_.ReleaseVmValue(cmd,36u,36u);return {NativeSpecialAdmission::QueueRejected,0u};}
    cv_.notify_all();if(!blocking)return {NativeSpecialAdmission::Queued,0u};
    ++waiters_;cv_.wait(lock,[&]{return ops_.ReadWord(cmd+8u)!=0u;});
    const auto value=ops_.ReadWord(cmd+20u);ops_.ReleaseVmValue(cmd,36u,36u);--waiters_;cv_.notify_all();return {NativeSpecialAdmission::Queued,value};
  }
  // The source ticket index is eight bits; generation protects native callers
  // from observing an unrelated request after slot reuse. Do not expose source
  // ticket operations concurrently. All ticket metadata is gate-owned.
  template<class Fill> NativeDisposalTicket SubmitTicket(U opcode,Fill fill){
    if(active_==this)return {NativeSpecialAdmission::Invalid,0u};
    std::unique_lock lock(gate_);
    cv_.wait(lock,[&]{return !running_||closing_||ops_.ReadWord(Queue()+28u)<capacity_;});
    if(!running_||closing_)return {NativeSpecialAdmission::QueueRejected,0u};
    if(!tickets_initialized_){
      ops_.WriteWord(service_+3160u,0u);
      for(U i=0;i<256u;++i){ops_.WriteWord(service_+88u+12u*i,0u);ops_.WriteWord(service_+92u+12u*i,0u);ops_.WriteWord(service_+96u+12u*i,0u);}
      tickets_initialized_=true;
    }
    bool free=false;for(auto t:tickets_)if(!t){free=true;break;}
    if(!free||serial_==0x00ffffffffffffffull)return {NativeSpecialAdmission::QueueRejected,0u};
    const auto cmd=ops_.AllocateVmValue(36u,36u);
    if(!cmd)return {NativeSpecialAdmission::AllocationFailed,0u};
    const auto i=ReserveOriginalDisposalTicket(service_,ops_);
    if(tickets_[i])std::terminate();
    const auto token=(++serial_<<8u)|i;tickets_[i]=token;
    ops_.WriteWord(service_+88u+12u*i,0u);ops_.WriteWord(service_+96u+12u*i,0u);
    ops_.WriteWord(cmd,opcode);ops_.WriteWord(cmd+4u,0u);ops_.WriteWord(cmd+8u,0u);ops_.WriteWord(cmd+12u,i);
    ops_.WriteWord(cmd+16u,0u);ops_.WriteWord(cmd+20u,0u);ops_.WriteByte(cmd+24u,0u);ops_.WriteWord(cmd+28u,0u);ops_.WriteWord(cmd+32u,0u);
    fill(cmd);
    if(!EnqueueOriginalDisposalRing(Queue(),cmd,0u,ring_)){
      ReleaseOriginalDisposalTicketNative(service_,i,ops_);tickets_[i]=0u;ops_.ReleaseVmValue(cmd,36u,36u);return {NativeSpecialAdmission::QueueRejected,0u};
    }
    cv_.notify_all();return {NativeSpecialAdmission::Queued,token};
  }
 public:
  // Poll or consume a completed ticket, including after Stop. Early consume
  // does not release the slot. Tokens are local to this worker's lifetime.
  NativeDisposalTicketResult ReadTicket(std::uint64_t token,bool consume=false){
    if(active_==this||!token)return {NativeDisposalTicketState::Invalid,0u};
    std::lock_guard lock(gate_);const U i=static_cast<U>(token&255u);
    if(tickets_[i]!=token)return {NativeDisposalTicketState::Invalid,0u};
    if(!PollOriginalDisposalTicketNative(service_,i,ops_))return {NativeDisposalTicketState::Pending,0u};
    const auto value=ReadOriginalDisposalTicketResult(service_,i,ops_);
    if(consume){ReleaseOriginalDisposalTicketNative(service_,i,ops_);tickets_[i]=0u;}
    return {NativeDisposalTicketState::Complete,value};
  }
  NativeDisposalTicket InvokeObjectAsync(U object,U argument,U prepare,U value)
    requires requires(Ops& o,U v){o.CallOriginalDisposalPrepare(v,v,v,v);o.CallOriginalDisposalExecute(v,v,v,v);}{
    if(!object)return {NativeSpecialAdmission::Invalid,0u};
    return SubmitTicket(5u,[&](U cmd){ops_.WriteWord(cmd+28u,object);ops_.WriteWord(cmd+32u,argument);ops_.WriteWord(cmd+16u,prepare);ops_.WriteWord(cmd+20u,value);});
  }
  NativeDisposalTicket ResolveResourceAsync(U pointer)
    requires requires(Ops& o,U v){o.CallOriginalDisposalResolve(v,v);o.CallOriginalDisposalResolved(v);}{
    if(!pointer)return {NativeSpecialAdmission::Invalid,0u};
    return SubmitTicket(6u,[&](U cmd){ops_.WriteWord(cmd+32u,pointer);});
  }
  // Ownership of the entire list transfers only on successful admission.
  NativeDisposalTicket DisposeListAsync(U list)
    requires requires(Ops& o,U v){o.CallOriginalDisposalDelete(v,v);o.CallOriginalDisposalDestructor(v,v,v);}{
    if(!list)return {NativeSpecialAdmission::Invalid,0u};
    return SubmitTicket(7u,[&](U cmd){ops_.WriteWord(cmd+28u,list);});
  }
  // Real FIFO completion marker; not a drain-until-empty polling loop.
  bool Barrier(){return SubmitCall(1u,true,[](U){}).admission==NativeSpecialAdmission::Queued;}
  // Only known, live source objects and callable source virtuals may be used.
  // Source self-invocation is intentionally not exposed by this host lane.
  NativeDisposalCallResult InvokeObject(U object,U argument,U prepare,U value)
    requires requires(Ops& o,U v){o.CallOriginalDisposalPrepare(v,v,v,v);o.CallOriginalDisposalExecute(v,v,v,v);}{
    if(!object)return {NativeSpecialAdmission::Invalid,0u};
    return SubmitCall(4u,true,[&](U cmd){ops_.WriteWord(cmd+28u,object);ops_.WriteWord(cmd+32u,argument);ops_.WriteWord(cmd+16u,prepare);ops_.WriteWord(cmd+20u,value);});
  }
  NativeDisposalCallResult InvokeFunction(U function,U argument,bool blocking)
    requires requires(Ops& o,U v){o.CallOriginalDisposalFunction(v,v);}{
    if(!function)return {NativeSpecialAdmission::Invalid,0u};
    return SubmitCall(8u,blocking,[&](U cmd){ops_.WriteWord(cmd+28u,function);ops_.WriteWord(cmd+32u,argument);});
  }
  // Fast admission for callers that independently pin all stream objects.
  template<class Open> NativeSpecialWorkerResult Submit(U owner,U key,U prepare,U count,bool blocking,Open open){
    return SubmitImpl<false>(owner,key,prepare,count,blocking,open);
  }
  // Archive opening can replace a cached stream and invalidate its source
  // address. Drain prior queued requests before the open callback runs.
  // The worker holds gate_ throughout load; empty queue under that same
  // gate also means there is no in-flight consumer. This policy trades
  // queue depth for safe archive mutation; use it for every mutating open.
  // External code must not close/reconfigure archives during the worker's life.
  template<class Open> NativeSpecialWorkerResult SubmitWithExclusiveOpen(U owner,U key,U prepare,U count,bool blocking,Open open){
    return SubmitImpl<true>(owner,key,prepare,count,blocking,open);
  }
  // Drain accepted commands; reject new submissions before joining. Retained
  // commands are freed by their producers before destruction of the ring.
  // Manager retirement is separate, after all ticket consumers have finished.
  bool Stop(){
    if(active_==this)return false;
    std::lock_guard life(lifecycle_);std::unique_lock lock(gate_);
    if(!running_)return true;
    closing_=true;cv_.notify_all();
    cv_.wait(lock,[&]{return ops_.ReadWord(Queue()+28u)<capacity_;});
    if(!stop_cmd_||!EnqueueOriginalDisposalRing(Queue(),stop_cmd_,0u,ring_))std::terminate();
    cv_.notify_all();lock.unlock();thread_.join();lock.lock();
    cv_.wait(lock,[&]{return waiters_==0u;});
    DestroyOriginalDisposalRing(Queue(),ring_);ops_.WriteWord(service_+12u,0u);running_=false;retired_=true;return true;
  }
  // Opt-in retirement of the original manager's owned descriptor tree and
  // tagged storage. Caller must prove exclusive global ownership, exclude
  // all external source calls, and keep the enclosing object/backing alive.
  // Do not tear down while tickets or special-owner resources remain live.
  // Native thread was already joined; never invoke guest thread-exit here.
  bool RetireOwnedManager()
    requires requires(Ops& o,U v){o.CallOriginalDisposalTaggedFree(v);o.CallOriginalDisposalDescriptorRelease(v);}{
    if(active_==this)return false;
    std::lock_guard life(lifecycle_);std::lock_guard lock(gate_);
    if(!retired_||manager_retired_||ops_.ReadWord(0x82e72ddcu)!=service_)return false;
    for(auto token:tickets_)if(token)return false;
    if(ops_.ReadWord(0x82e68584u+32u)||ops_.ReadWord(0x82e68584u+40u))return false;
    OriginalOwnerRegistryStorage<Ops> tree(ops_);
    RetireOriginalDisposalManagerState(service_+4u,ops_,[&](U t,U n){tree.EraseRegistryEntry(t,n);});
    manager_retired_=true;return true;
  }
};
} // namespace hulk::eor::source_fields
