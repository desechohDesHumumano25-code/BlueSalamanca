#pragma once
#include <atomic>
#include <cstdint>
#include <limits>
// Scope: one GUI owner; no new operation until that owner consumed the signaled
// worker and its exact mailbox record. Epoch and phase are one atomic word.
// Commits permission for ONE call, not proof of provider receipt or application.
namespace fx134 {
enum class CloseRoute {keepVisibleDraining,otherPending,closeNow};
inline CloseRoute closeRoute(bool effectActive,bool anotherPending)noexcept{
 return effectActive?CloseRoute::keepVisibleDraining:anotherPending?CloseRoute::otherPending:CloseRoute::closeNow;
}
struct Operation{
 enum : uint64_t {armed=1,committed=2,closed=3};
 std::atomic<uint64_t> token{0};std::atomic<uint64_t> end{0};
 uint64_t serial=0,current=0;bool inDrain=false;
 uint64_t begin(uint64_t now,uint64_t budget) noexcept {
  if(current||!budget||now>(std::numeric_limits<uint64_t>::max)()-budget||serial>=((std::numeric_limits<uint64_t>::max)()>>2))return 0;
  current=++serial;inDrain=false;end.store(now+budget);token.store(current*4+armed);return current;
 }
 bool issue(uint64_t id,uint64_t now) noexcept {
  if(!id||id>((std::numeric_limits<uint64_t>::max)()>>2)||now>=end.load())return false;
  auto expected=id*4+armed;return token.compare_exchange_strong(expected,id*4+committed);
 }
 void revoke(uint64_t id) noexcept {if(!id||id>((std::numeric_limits<uint64_t>::max)()>>2))return;auto expected=id*4+armed;token.compare_exchange_strong(expected,id*4+closed);}
 bool issued(uint64_t id)const noexcept{return id&&id<=((std::numeric_limits<uint64_t>::max)()>>2)&&token.load()==id*4+committed;}
 bool due(uint64_t now)const noexcept{return current&&now>=end.load();}
 bool draining()const noexcept{return inDrain;}
 void drain(uint64_t id)noexcept{if(current&&id==current){revoke(id);inDrain=true;}}
 bool accept(uint64_t id,bool signaled,bool exactResult)noexcept{if(!current||id!=current||!signaled||!exactResult)return false;revoke(current);token.store(0);current=0;inDrain=false;return true;}
 bool active()const noexcept{return current!=0;}uint64_t id()const noexcept{return current;}
 bool neverStarted(uint64_t value)noexcept{if(!current||current!=value||issued(value))return false;revoke(value);token.store(0);current=0;inDrain=false;return true;} // UI only after CreateThread returned NULL / no attempt.
};
}
