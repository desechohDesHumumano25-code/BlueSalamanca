#pragma once
// Local validation probes only. No app identity/content, model time or external clock.
#include <array>
#include <cstddef>
#include <utility>
#include <cstdint>
#include <limits>
#include <string>
namespace calcmetric {
enum class Phase:size_t{initial,remoteStamp,presentation,confirmation,effectPre,effectRead,count};
inline constexpr size_t phaseCount=static_cast<size_t>(Phase::count);
inline constexpr std::array<const char*,phaseCount> names={"inicial","transporte","presentacion","confirmacion","efecto_pre","efecto_lectura"};
struct Counter {
 uint64_t attempts{},completed{},passed{},errors{},timed{},missing{};
 int64_t ticks{};
 bool overflow{};
};
using Metrics=std::array<Counter,phaseCount>;
inline void up(uint64_t& n,bool& overflow)noexcept{
 if(n==(std::numeric_limits<uint64_t>::max)())overflow=true;else ++n;
}
inline void duration(Counter& c,int64_t a,int64_t b)noexcept{
 if(a<=0||b<a){up(c.missing,c.overflow);return;}
 const auto delta=b-a;
 if(delta>(std::numeric_limits<int64_t>::max)()-c.ticks){c.overflow=true;up(c.missing,c.overflow);return;}
 c.ticks+=delta;up(c.timed,c.overflow);
}
inline int64_t qpc()noexcept{LARGE_INTEGER q{};return QueryPerformanceCounter(&q)?q.QuadPart:0;}
// Normal true and false returns both complete a validation. An exception is recorded separately
// and rethrown. Its measured duration contributes, when clock endpoints are trustworthy.
// Missing clock never changes a guard result. Never call a validation twice.
template<class Probe,class Clock>
inline bool measure(Metrics& metrics,Phase phase,Probe&& probe,Clock&& clock){
 auto& c=metrics[static_cast<size_t>(phase)];up(c.attempts,c.overflow);
 const auto a=clock();
 try{
  bool result=probe();
  up(c.completed,c.overflow);if(result)up(c.passed,c.overflow);
  duration(c,a,clock());return result;
 }catch(...){
  up(c.errors,c.overflow);duration(c,a,clock());throw;
 }
}
template<class Probe>
inline bool measure(Metrics& metrics,Phase phase,Probe&& probe){
 return measure(metrics,phase,std::forward<Probe>(probe),[]() noexcept{return qpc();});
}
inline constexpr size_t fieldsPerPhase=8;
inline std::string columns(){
 std::string out;
 for(auto phase:names)for(auto field:{"intentos","completados","validos","errores","muestras","sin_reloj","ms_sumados","desborde"}){
  out+=",calc_";out+=phase;out+="_";out+=field;
 }
 return out;
}
inline std::string csv(Metrics const& metrics,bool relevant,int64_t hz){
 std::string out;
 for(auto const& c:metrics){
  if(!relevant){out.append(fieldsPerPhase,',');continue;}
  for(auto n:{c.attempts,c.completed,c.passed,c.errors,c.timed,c.missing})out+=","+std::to_string(n);
  out+=",";
  // Only sum observed durations; if all samples missing or saturated, don't invent 0 ms.
  if(c.timed&&hz>0&&!c.overflow){char b[64]{};sprintf_s(b,"%.3f",double(c.ticks)*1000./double(hz));out+=b;}
  out+=c.overflow?",1":",0";
 }
 return out;
}
inline std::wstring summary(Metrics const& m,int64_t hz){
 uint64_t attempts=0,normal=0,timed=0,missing=0;long double ticks=0;bool overflow=false;
 auto add=[&](uint64_t& n,uint64_t x){if(x>(std::numeric_limits<uint64_t>::max)()-n)overflow=true;else n+=x;};
 for(auto const& c:m){add(attempts,c.attempts);add(normal,c.completed);add(timed,c.timed);add(missing,c.missing);ticks+=static_cast<long double>(c.ticks);overflow|=c.overflow;}
 if(overflow)return L"Calc: total no representable; revisá los avisos de desborde por fase.";
 wchar_t t[48]{};if(timed&&hz>0)swprintf_s(t,L"%.1f ms",double(ticks*1000/hz));else wcscpy_s(t,L"sin medición");
 return L"Calc: "+std::to_wstring(attempts)+L" intentos, "+std::to_wstring(normal)+L" retornos; suma local "+t+L" ("+std::to_wstring(timed)+L" muestras, "+std::to_wstring(missing)+L" sin reloj).";
}
// All fixtures use a synthetic clock and local counters; zero provider/UI/Bridge calls.
inline unsigned tests(auto emit){
 unsigned n=0;auto check=[&](bool ok,const char* label){++n;emit(ok,label);};
 Metrics m{};using P=Phase;constexpr auto idx=[](P p){return static_cast<size_t>(p);};
 int calls=0;int64_t stamp=100;auto clock=[&](){return stamp+=10;};
 bool pass=measure(m,P::initial,[&](){++calls;return true;},clock);
 bool fail=measure(m,P::remoteStamp,[&](){++calls;return false;},clock);
 check(pass&&!fail&&calls==2&&m[idx(P::initial)].attempts==1&&m[idx(P::initial)].completed==1&&m[idx(P::initial)].passed==1&&m[idx(P::remoteStamp)].completed==1&&!m[idx(P::remoteStamp)].passed,"CM134_01_exact_one_validation_per_attempt_true_and_false");
 bool threw=false;try{measure(m,P::presentation,[&]()->bool{++calls;throw 12;},clock);}catch(int v){threw=v==12;}
 check(threw&&calls==3&&m[idx(P::presentation)].attempts==1&&!m[idx(P::presentation)].completed&&m[idx(P::presentation)].errors==1&&m[idx(P::presentation)].timed==1&&m[idx(P::presentation)].ticks==10,"CM134_02_exception_not_swallowed_duration_counted_separately");
 bool missing=measure(m,P::confirmation,[](){return true;},[](){return int64_t(0);});
 check(missing&&m[idx(P::confirmation)].completed==1&&m[idx(P::confirmation)].passed==1&&m[idx(P::confirmation)].missing==1&&!m[idx(P::confirmation)].timed,"CM134_03_missing_clock_never_changes_guard");
 int k=0;measure(m,P::effectPre,[](){return true;},[&](){return k++==0?int64_t(100):int64_t(80);});
 check(m[idx(P::effectPre)].missing==1&&!m[idx(P::effectPre)].timed&&!m[idx(P::effectPre)].ticks,"CM134_04_backwards_clock_missing_not_negative");
 measure(m,P::effectRead,[](){return true;},clock);measure(m,P::effectRead,[](){return false;},clock);
 check(m[idx(P::effectRead)].attempts==2&&m[idx(P::effectRead)].completed==2&&m[idx(P::effectRead)].passed==1&&m[idx(P::effectRead)].ticks==20&&m[idx(P::effectRead)].timed==2,"CM134_05_repeated_read_aggregates_only_this_phase");
 Metrics copy=m;measure(copy,P::effectRead,[](){return true;},clock);
 check(copy[idx(P::effectRead)].attempts==3&&m[idx(P::effectRead)].attempts==2&&Metrics{}[idx(P::initial)].attempts==0,"CM134_06_snapshots_independent_and_no_global_counter");
 auto row=csv(m,true,1000);auto hidden=csv(m,false,1000);
 check(row.find(",2,2,1,0,2,0,20.000,0")!=row.npos&&row.find(",1,1,1,0,0,1,,0")!=row.npos&&hidden==std::string(fieldsPerPhase*phaseCount,','),"CM134_07_only_measured_sums_noncalc_fields_blank");
 Metrics zero{};measure(zero,P::initial,[](){return true;},[](){return int64_t(17);});
 check(csv(zero,true,1000).starts_with(",1,1,1,0,1,0,0.000,0"),"CM134_08_measured_zero_distinct_from_missing");
 Counter full;full.ticks=(std::numeric_limits<int64_t>::max)()-1;duration(full,10,12);full.attempts=(std::numeric_limits<uint64_t>::max)();up(full.attempts,full.overflow);
 check(full.overflow&&full.ticks==(std::numeric_limits<int64_t>::max)()-1&&full.missing==1&&full.attempts==(std::numeric_limits<uint64_t>::max)(),"CM134_09_saturation_never_wraps");
 check(columns().starts_with(",calc_inicial_intentos")&&columns().ends_with(",calc_efecto_lectura_desborde"),"CM134_10_fixed_anon_csv_columns");
 check(summary(m,1000).find(L"7 intentos, 6 retornos; suma local 50.0 ms (5 muestras, 2 sin reloj)")!=std::wstring::npos,"CM134_11_panel_counts_and_total_across_all_phases");
 check(summary(Metrics{},1000).find(L"sin medición")!=std::wstring::npos,"CM134_12_no_duration_is_not_zero_in_panel");
 return n;
}
}
