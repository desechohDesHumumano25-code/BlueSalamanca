#pragma once
#include <atomic>
#include <memory>
#include <new>
#include <string>
// No HWND, UIA, input, provider COM objects, filesystem or bridge. The
// operations below exercise the actual gate against a finite fake provider.
namespace effectTest134 {
struct OwnedHandle {
 HANDLE h{};
 explicit OwnedHandle(HANDLE v=nullptr):h(v){}
 ~OwnedHandle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
 OwnedHandle(OwnedHandle const&)=delete;
 OwnedHandle& operator=(OwnedHandle const&)=delete;
};
struct FakeProvider {
 std::atomic<unsigned> calls{};
 bool apply(fx134::Operation& op,uint64_t epoch,uint64_t now){
  if(!op.issue(epoch,now))return false;
  calls.fetch_add(1);
  return true;
 }
};
struct Work {
 fx134::Operation op;
 FakeProvider provider;
 uint64_t id{};
 std::atomic<bool> result{false};
 OwnedHandle started{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
 OwnedHandle release{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
 bool ready()const{return started.h&&release.h;}
};
DWORD WINAPI worker(void* pv) noexcept {
 // The test may stop waiting on scheduling failure. Shared ownership keeps
 // context and both events alive until even that late worker exits.
 std::unique_ptr<std::shared_ptr<Work>> box(static_cast<std::shared_ptr<Work>*>(pv));
 auto q=*box;
 bool yes=q->provider.apply(q->op,q->id,105);
 SetEvent(q->started.h);
 // Finite simulated provider operation. There is deliberately no notification
 // to the UI on completion. Signal comes from actual Windows thread handle.
 if(WaitForSingleObject(q->release.h,3000)!=WAIT_OBJECT_0)return 3;
 q->result.store(yes);
 return 0;
}
inline HANDLE launch(std::shared_ptr<Work> const& q){
 auto p=new(std::nothrow) std::shared_ptr<Work>(q);if(!p)return nullptr;
 HANDLE h=CreateThread(nullptr,0,worker,p,0,nullptr);
 if(!h)delete p;return h;
}
struct Race {
 fx134::Operation op;FakeProvider provider;uint64_t id{};
 OwnedHandle start{CreateEventW(nullptr,TRUE,FALSE,nullptr)};
};
struct Contestant {std::shared_ptr<Race> race;bool revoke;};
DWORD WINAPI contend(void* x) noexcept {
 std::unique_ptr<Contestant> c(static_cast<Contestant*>(x));
 if(WaitForSingleObject(c->race->start.h,3000)!=WAIT_OBJECT_0)return 3;
 if(c->revoke)c->race->op.revoke(c->race->id);
 else c->race->provider.apply(c->race->op,c->race->id,105);
 return 0;
}
inline HANDLE racer(std::shared_ptr<Race> const& q,bool revoke){
 auto c=new(std::nothrow) Contestant{q,revoke};if(!c)return nullptr;
 HANDLE h=CreateThread(nullptr,0,contend,c,0,nullptr);if(!h)delete c;return h;
}
}
inline int selftestEfecto134(){
 using namespace effectTest134;
 unsigned total=0,failed=0;
 auto check=[&](bool pass,char const* label){
  ++total;failed+=!pass;
  auto s=std::string(pass?"PASS ":"FAIL ")+label+"\r\n";
  DWORD n{};WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),s.data(),DWORD(s.size()),&n,nullptr);
 };
 {
  fx134::Operation op;FakeProvider p;
  auto id=op.begin(100,20);
  bool first=id&&op.active()&&op.id()==id&&p.apply(op,id,101);
  check(first&&p.calls.load()==1&&op.issued(id)&&!p.apply(op,id,102)&&p.calls.load()==1,
        "FX134_01_one_linearized_provider_call_no_retry");
  check(!op.accept(id,false,true)&&op.active()&&!op.accept(id,true,false)&&op.active()&&
        !op.accept(id+1,true,true)&&op.active(),"FX134_02_requires_signaled_exact_same_epoch");
  check(op.accept(id,true,true)&&!op.active()&&!op.accept(id,true,true),
        "FX134_03_consumption_once_only");
  auto next=op.begin(200,20);
  check(next&&id!=next&&!p.apply(op,id,201)&&!op.accept(id,true,true)&&op.active(),
        "FX134_04_old_epoch_cannot_issue_or_consume_new_operation");
  op.revoke(next);
  check(!p.apply(op,next,202)&&p.calls.load()==1,"FX134_05_revoke_before_issue_no_effect");
 }
 {
  fx134::Operation op;FakeProvider p;auto id=op.begin(100,20);
  check(!op.due(119)&&op.due(120)&&!p.apply(op,id,120)&&p.calls.load()==0,
        "FX134_06_deadline_blocks_new_provider_issue");
  op.drain(id);
  check(op.active()&&op.draining()&&!p.apply(op,id,121),"FX134_07_expiry_drains_not_unlocks");
  op.drain(id);op.drain(id+1);
  check(op.active()&&op.draining()&&op.id()==id&&op.begin(130,20)==0,
        "FX134_08_repeated_close_keeps_old_handle_epoch_no_new_operation");
  check(!op.accept(id,false,true)&&!op.accept(id,true,false)&&op.active()&&op.draining(),
        "FX134_09_missing_result_or_unsignaled_worker_stays_draining");
  bool visible=false;
  // Model of UI presentation rule: query draining BEFORE consuming the exact
  // worker result. It is consumed internally but never displayed if revoked.
  bool allowed=!op.draining();if(op.accept(id,true,true)&&allowed)visible=true;
  check(!visible&&!op.active(),"FX134_10_draining_result_consumed_internally_not_shown_MODEL");
 }
 {
  fx134::Operation op;FakeProvider p;auto id=op.begin(100,20);
  bool first=p.apply(op,id,101);op.revoke(id);op.drain(id);
  check(first&&op.issued(id)&&p.calls.load()==1&&!p.apply(op,id,102)&&op.active(),
        "FX134_11_issued_then_revoked_remains_issued_never_undone_or_retried");
 }
 {
  // Actual Win32 worker / wait events, not UIA. No completion notification.
  auto q=std::make_shared<Work>();q->id=q->op.begin(100,20);
  OwnedHandle th(q->ready()?launch(q):nullptr);
  bool running=th.h&&WaitForSingleObject(q->started.h,4000)==WAIT_OBJECT_0;
  bool signaled=th.h&&WaitForSingleObject(th.h,0)==WAIT_OBJECT_0;
  check(running&&!signaled&&q->provider.calls.load()==1&&q->op.issued(q->id),
        "FX134_12_real_worker_handle_unsignaled_after_fake_issue");
  q->op.drain(q->id);
  bool handleReleased=q->op.accept(q->id,signaled,true);
  check(running&&!handleReleased&&q->op.active()&&q->op.draining()&&!q->result.load(),
        "FX134_13_real_unsignaled_handle_never_releases_drain_slot");
  if(q->release.h)SetEvent(q->release.h);
  bool reaped=th.h&&WaitForSingleObject(th.h,4000)==WAIT_OBJECT_0;
  DWORD code=99;
  if(reaped&&!GetExitCodeThread(th.h,&code))reaped=false;
  // Timer poll fallback has exactly the same signaled+matching-result test.
  bool keepHidden=q->op.draining();
  bool consumed=q->op.accept(q->id,reaped,reaped&&code==0&&q->result.load());
  check(reaped&&consumed&&keepHidden&&!q->op.active(),
        "FX134_14_lost_notification_real_handle_poll_reaps_exact_result");
  check(consumed&&!q->op.accept(q->id,reaped,true)&&q->provider.calls.load()==1,
        "FX134_15_real_worker_result_cannot_be_double_consumed_or_retried");
 }
 {
  // Two competing issue attempts and a simultaneous revoke; all share the
  // gate, not a mock counter. At most one wins before revocation.
  auto q=std::make_shared<Race>();q->id=q->op.begin(100,20);
  OwnedHandle a(q->start.h?racer(q,false):nullptr),b(q->start.h?racer(q,false):nullptr),c(q->start.h?racer(q,true):nullptr);
  if(q->start.h)SetEvent(q->start.h);
  bool joined=a.h&&b.h&&c.h;
  bool allExit=true;
  for(auto h:{a.h,b.h,c.h}){DWORD code=99;if(!h||WaitForSingleObject(h,4000)!=WAIT_OBJECT_0||!GetExitCodeThread(h,&code)||code!=0)allExit=false;}
  auto effects=q->provider.calls.load();
  check(joined&&allExit&&effects<=1&&q->op.issued(q->id)==(effects==1)&&!q->provider.apply(q->op,q->id,106)&&q->provider.calls.load()==effects,
        "FX134_16_real_threads_competing_issue_revoke_at_most_one_effect");
 }
 // V0.13.3 WM_CLOSE hid a panel with an unresolved worker; compare the old
 // predicate with the actual V0.13.4 route used by WM_CLOSE below.
 {fx134::Operation op;auto id=op.begin(500,12);op.drain(id);
  const bool priorHides=true; // old source: running -> ShowWindow(SW_HIDE)
  check(priorHides&&fx134::closeRoute(op.active(),false)==fx134::CloseRoute::keepVisibleDraining&&fx134::closeRoute(op.active(),true)==fx134::CloseRoute::keepVisibleDraining,"FX134_17_legacy_hidden_vs_real_close_route_before_completion");
  check(op.accept(id,true,true)&&fx134::closeRoute(op.active(),false)==fx134::CloseRoute::closeNow,"FX134_18_close_after_matching_return_only");}
 auto summary="TOTAL "+std::to_string(total-failed)+"/"+std::to_string(total)+" PASS; finite fake provider, real thread/event waits, UI presentation model only; NO GUI/UIA/BRIDGE.\r\n";
 DWORD n{};WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),summary.data(),DWORD(summary.size()),&n,nullptr);
 return failed||total!=18?1:0;
}
