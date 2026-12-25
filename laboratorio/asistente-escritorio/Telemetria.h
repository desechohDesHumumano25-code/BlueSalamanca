#pragma once
#include "CalcMetricas134.h"
// All elapsed times share the local QPC domain. There is no remote clock conversion.
namespace telemetry {
enum class DrawEffect {none,complete,partial,unchanged,uncertain};
struct Trace {
 DrawEffect drawEffect=DrawEffect::none;
 std::string local,mode;
 int64_t click{},frame{},png{},delegateStart{},accepted{},waitStart{},waitExit{},read{},proposal{},received{},visible{},confirm{},verified{};
 // timeout = CLI report, watchdog = local helper deadline, cancelled = local wait interrupted.
 // discarded only means permission/result became stale, not necessarily a human cancellation.
 bool displayed{}, timeout{}, blocked{}, discarded{}, cancelled{}, watchdog{};
 // Duration as reported by an exact terminal header; not local elapsed or remote stage timing.
 int reportedN=-1;char reportedUnit{};
 calcmetric::Metrics calc{};
};
inline int64_t now() noexcept {LARGE_INTEGER t{};return QueryPerformanceCounter(&t)?t.QuadPart:0;}
inline Trace begin(std::string kind){
 Trace t;t.click=now();t.local=guidNonce();t.mode=std::move(kind);return t;
}
inline std::string ms(int64_t origin,int64_t stamp,int64_t hz) {
 if(origin<=0||stamp<origin||hz<=0)return "";
 char b[48]{};sprintf_s(b,"%.3f",double(stamp-origin)*1000./double(hz));return b;
}
inline std::string csv(Trace const& t,int64_t hz,bool effect,bool rejected=false){
 if(!asciiHex(t.local,32)||(t.mode!="bloc"&&t.mode!="consulta"&&t.mode!="visor"&&t.mode!="siete"&&t.mode!="apertura"&&t.mode!="lienzo")||hz<=0||!t.click)return {};
 if(rejected&&(effect||t.mode!="siete"))return {};
 auto state=rejected?"confirmacion_bloqueada":effect?(t.verified?"verificado":"incierto"):t.watchdog?"watchdog_local":t.timeout?"timeout_cli":t.cancelled?"espera_cancelada_local":t.blocked?"bloqueado":t.discarded?"descartado":t.displayed?"visible":"sin_propuesta";
 if(effect&&t.mode=="lienzo")switch(t.drawEffect){case DrawEffect::complete:state=t.verified?"verificado_completo":"incierto";break;case DrawEffect::partial:state=t.verified?"verificado_parcial":"incierto";break;case DrawEffect::unchanged:state=t.verified?"sin_cambio":"incierto";break;case DrawEffect::uncertain:state="incierto";break;default:state="incierto";break;}
 std::string s="id,modo,estado,cuadro,png,delegate_inicio,aceptado,wait_inicio,wait_fin,lectura,parseo,recepcion,visible,confirmacion,efecto"+calcmetric::columns()+",timeout_cli,watchdog_local,espera_cancelada_local,bloqueado,descartado,duracion_reportada,unidad_reportada\r\n";
 s+=t.local+","+t.mode+","+state;
 for(auto stamp:{t.frame,t.png,t.delegateStart,t.accepted,t.waitStart,t.waitExit,t.read,t.proposal,t.received,t.visible,t.confirm,t.verified})s+=","+ms(t.click,stamp,hz);
 s+=calcmetric::csv(t.calc,t.mode=="visor"||t.mode=="siete",hz);
 // Retain simultaneous conditions independently instead of masking them by the summary label.
 for(bool flag:{t.timeout,t.watchdog,t.cancelled,t.blocked,t.discarded})s+=flag?",1":",0";
 if(t.reportedN>=0&&t.reportedN<=99999&&(t.reportedUnit=='s'||t.reportedUnit=='m')){
  s+=","+std::to_string(t.reportedN)+","+(t.reportedUnit=='s'?"s":"min");
 }else s+=",,";
 return s+"\r\n";
}
inline bool write(Trace const& t,bool effect,bool rejected=false) noexcept {
 try{
  LARGE_INTEGER hz{};if(!QueryPerformanceFrequency(&hz)||!approvedDir())return false;
  auto body=csv(t,hz.QuadPart,effect,rejected);if(body.empty())return false;
  auto root=exeDir()+L"Trazas";
  WinHandle dir;RequestFolder::pinDir(dir,root);
  auto path=root+L"\\"+wide(t.local)+(rejected?L"-confirmacion-bloqueada.csv":effect?L"-efecto.csv":L".csv");
  WinHandle f(CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));
  DWORD n{};return f.h!=INVALID_HANDLE_VALUE&&WriteFile(f.h,body.data(),DWORD(body.size()),&n,nullptr)&&n==body.size();
 }catch(...){return false;}
}
inline bool present(Trace& t,bool ok) noexcept{
 // UI synchronously updated. This is not a measurement of monitor scan-out.
 t.displayed=ok;if(ok)t.visible=now();return write(t,false);
}
inline bool effect(Trace& t,bool ok) noexcept{
 if(!ok)t.verified=0;return write(t,true);
}

 // Pure fixtures. No file writes, UI, process, or Bridge.
 inline unsigned telemetry132Tests(auto emit){
  unsigned count=0;auto check=[&](bool ok,const char* label){++count;emit(ok,label);};
  Trace t;t.local=std::string(32,'f');t.mode="consulta";t.click=100;t.waitExit=245;t.read=250;t.proposal=260;t.received=265;t.visible=275;t.displayed=true;
  auto row=[](Trace const& a,bool effect=false){return csv(a,1000,effect);};
  const auto base=row(t);
  check(base.find(",visible,")!=base.npos&&base.find("145.000,150.000,160.000,165.000,175.000")!=base.npos&&base.ends_with(",0,0,0,0,0,,\r\n"),"T132_01_local_offsets_and_missing_report");
  t.displayed=false;t.cancelled=true;t.blocked=true;
  auto cancelled=row(t);
  check(cancelled.find(",espera_cancelada_local,")!=cancelled.npos&&cancelled.ends_with(",0,0,1,1,0,,\r\n"),"T132_02_local_cancel_not_timeout_block_conserved");
  t.cancelled=false;t.discarded=true;
  auto discarded=row(t);
  check(discarded.find(",bloqueado,")!=discarded.npos&&discarded.ends_with(",0,0,0,1,1,,\r\n"),"T132_03_stale_not_human_cancel");
  t.timeout=true;
  auto expired=row(t);
  check(expired.find(",timeout_cli,")!=expired.npos&&expired.ends_with(",1,0,0,1,1,,\r\n"),"T132_04_cli_timeout_and_discarded");
  t.timeout=false;t.watchdog=true;t.reportedN=9;t.reportedUnit='s';
  auto watchdog=row(t);t.reportedN=2;t.reportedUnit='m';
  check(watchdog.find(",watchdog_local,")!=watchdog.npos&&watchdog.ends_with(",0,1,0,1,1,9,s\r\n")&&row(t).ends_with(",0,1,0,1,1,2,min\r\n"),"T132_05_watchdog_and_duration_distinct");
  t.reportedN=100000;t.reportedUnit='s';bool capped=row(t).ends_with(",,\r\n");t.reportedN=-1;capped&=row(t).ends_with(",,\r\n");t.reportedN=3;t.reportedUnit=',';capped&=row(t).ends_with(",,\r\n");
  check(capped,"T132_06_invalid_report_never_serialized");
  t.mode="private,token\r\n";bool privacy=row(t).empty();t.mode="consulta";t.local="path";privacy&=row(t).empty();
  check(privacy,"T132_07_reject_non_allowlisted_identity_and_mode");
  t.local=std::string(32,'f');t.verified=300;t.reportedN=0;t.reportedUnit='s';
  auto effect=row(t,true);check(effect.find(",verificado,")!=effect.npos&&effect.ends_with(",0,1,0,1,1,0,s\r\n"),"T132_08_effect_state_retains_transport_flags_and_zero_duration");
  t.mode="siete";t.verified=0;check(csv(t,1000,false,true).find(",confirmacion_bloqueada,")!=std::string::npos&&csv(t,1000,true,true).empty(),"CM134_13_rejected_confirm_separate_row_not_fake_effect");
  return count;
 }
}
