#pragma once
// One bounded transport for the five legacy request types and the canvas.
inline auto canvasArgs(Operation op,std::string const& n,std::wstring_view order,std::string const& id){
 return cliArgs(op,n,order,id,Purpose::canvas);
}
struct CanvasDiagnosis{Why why;paint12::Choice c;};
inline CanvasDiagnosis canvasWait(std::string_view report,std::string const& id,std::string const& n,
 const std::string& cwd,std::wstring const& order,DWORD exitCode=0){
 auto d=classifyWait(report,id,n,cwd,order,exitCode,Purpose::canvas);return {d.why,d.drawing};
}
#include "Convivencia133.h"
namespace flow13 {
inline bool permit(bool current,bool revoked,bool closing,uint64_t now,uint64_t deadline){
 return current&&!revoked&&!closing&&now<deadline;
}
inline uint64_t until(uint64_t now,uint64_t deadline){
 return now>=deadline?0:now+(std::min)(deadline-now,uint64_t(ConfirmLimit));
}
inline bool canRelease(bool launched,bool linked){return !launched||linked;}
inline bool offer(Why why,bool active,bool cleaned,bool linked){
 return why==Why::ok&&active&&cleaned&&linked;
}
inline bool session(WinHandle& handle){try{
 if(!approvedDir())return false;
 auto base=labRoot();base.pop_back();
 if(legacy133::held.acquire(base)!=legacy133::Reason::ok)return false;
 handle.h=CreateFileW((base+L"\\Sesion.lock").c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 BY_HANDLE_FILE_INFORMATION m{};return labstore::plainIdentity(handle.h,m)&&!m.nFileSizeHigh&&!m.nFileSizeLow&&legacy133::held.still();
 }catch(...){return false;}}
// This private control record is never part of the trace or the shared directory.
// Precommit before delegate, clear only by the same handle. No user data or executable arguments.
#include "Reserva132.h"
inline bool isolated(Output const& iso){
 return report133::noRepo(iso);
}
// Explicit recovery is limited to wait on the precommitted id. No delegate, capture, UIA, or usable result.
struct Reply{Diagnosis result;std::string id;std::wstring error;};
using Register=std::function<void(std::string)>;
using Photo=std::function<std::vector<BYTE>()>;
struct Local {
 bool preDispatch() const {return legacy133::held.still();}
 void locate(Pending&) const{} // production: fixed private file beside the verified executable
 LocalCheck setup(){return preflight();}
 void begin(RequestFolder& box,Pending&,std::string const& nonce,Check active,bool recovery=false){box.begin(nonce,active,recovery);}
 template<class... Args> Output call(Args&&... args){return callCLI(std::forward<Args>(args)...);}
};
template<class Backend=Local>
inline int discardLateReceipt(Backend backend={},bool review=false,std::function<bool(Record132 const&)> explicitAbandon={}) noexcept{
 try{
  Pending lock;backend.locate(lock);if(!lock.load())return 11;
  const auto& n=lock.rec.nonce;const auto& id=lock.rec.id;Check yes=[](){return true;};RequestFolder box;
  backend.begin(box,lock,n,yes,true);
  if(review){
   // No network call, no retransmission, no stored proposal. Reject anything not bound to this ticket.
   if(!explicitAbandon||!explicitAbandon(lock.rec))return 22;
   if(!box.preserve(lock.rec.photo,lock.archive))return box.shareConflict()?23:21;
   return lock.archiveTicket(true)?0:15;
  }
  if(id.empty())return 20;
  if(!box.preserve(lock.rec.photo,lock.archive))return box.shareConflict()?23:21;
  auto cli=backend.setup();if(cli.error)return 12;
  auto empty=[&](){return box.empty();};
  if(!isolated(backend.call(Operation::gitIsolation,n,L"Descartar","",cli,empty)))return 13;
  auto out=backend.call(Operation::wait,n,L"Descartar",id,cli,empty,empty);
  if(!out.ended||out.reason!=Why::ok||!empty())return 14;
  // Exact terminal envelope suffices to retire the local reservation. Never interpret this late body.
  return terminalHeader132(out.text,id,utf8(box.lab),out.exitCode).linked&&lock.archiveTicket(false)?0:15;
 }catch(...){return 16;}
}
template<class Backend=Local>
inline Reply exchange(Purpose kind,std::wstring const& order,std::string const& n,
 Check active,Check keep,Register accepted,Photo encode,telemetry::Trace& t,Backend backend={}) noexcept{
 Reply r;RequestFolder box;Pending ticket;
 bool armed=false,intentAttempted=false,launched=false,registered=false,clean=true,terminal=false;
 Why outcome=Why::readError;
 auto photo=kind!=Purpose::launch;
 auto same=[&](){return photo?box.single():box.empty();};
 auto pinned=[&](){return same()&&active();};
 auto fail=[&](std::wstring msg){r.error=std::move(msg);throw hresult_error(E_ABORT);};
 try{
  auto cli=backend.setup();if(cli.error)fail(std::wstring(L"Sin envío. Revisá ")+cli.component);
  backend.begin(box,ticket,n,active);
  if(!ticket.available())fail(L"Hay un recibo previo sin resolver. Se bloqueó el envío. Consultá LEEME.");

  if(!ticket.create(kind,n))fail(L"No se pudo reservar el pedido antes de la foto.");
  armed=true;
  if(photo){
   auto bytes=encode();Wiper wipeOnExit{bytes};box.save(bytes,active,[&](ObjectID132 f){return ticket.identify(f);});t.png=box.closed;
  }
  auto isolation=backend.call(Operation::gitIsolation,n,order,"",cli,pinned);if(!isolated(isolation)){outcome=isolation.reason==Why::ok?Why::readError:isolation.reason;fail(std::wstring(L"La sonda Git no acreditó la ausencia de repositorio en el ámbito acotado del cliente. Sin envío. ")+report133::operationError(Operation::gitIsolation,outcome));}
  if(!pinned())fail(L"Se canceló el permiso antes de enviar.");

  intentAttempted=true;
  if(!ticket.intent())fail(L"Sin registro durable verificable del intento. No se inició otro pedido; revisión necesaria.");
  t.delegateStart=telemetry::now();
  auto currentSend=[&](){if constexpr(requires{backend.preDispatch();})return pinned()&&backend.preDispatch();else return pinned();};
   auto sent=backend.call(Operation::delegate,n,order,"",cli,currentSend,Check{},kind,&launched);
  const auto cwd=utf8(box.lab);
  r.id=report133::confirmedDelegate(sent,cwd);
  if(r.id.empty()){outcome=report133::delegateFailure(sent);fail(std::wstring(L"Sin recibo inequívoco de delegate. No se registró ningún ID ni se reenvía. ")+report133::operationError(Operation::delegate,outcome));}
  t.accepted=telemetry::now();
  if(!ticket.registerID(r.id))fail(L"Identificador recibido, sin registro local verificable.");
  registered=true;accepted(r.id);
  // Revoking the right to propose never creates a second job. Drain only the already accepted receipt.
  auto receipt=[&](){return keep()&&same();};
  t.waitStart=telemetry::now();
  auto wr=backend.call(Operation::wait,n,order,r.id,cli,receipt,keep,kind);
  t.waitExit=wr.exitAt;t.read=wr.readAt;
  if(!wr.ended||wr.reason!=Why::ok){
   outcome=wr.reason==Why::ok?Why::readError:wr.reason;
   if(wr.ended&&wr.exitCode!=0&&wr.reason==Why::empty)outcome=Why::cliExit;
  }else{
   auto header=terminalHeader132(wr.text,r.id,cwd,wr.exitCode);terminal=header.linked;
   if(terminal){t.reportedN=header.value;t.reportedUnit=header.unit;}
   r.result=classifyWait(wr.text,r.id,n,cwd,order,wr.exitCode,kind);
   outcome=r.result.why;t.proposal=telemetry::now();
  }
  if(outcome!=Why::ok)r.error=whyText(outcome);
 }catch(hresult_error const& e){
  if(r.error.empty()){
   wchar_t s[130]{};swprintf_s(s,L"Pedido bloqueado (0x%08lX). Sin acción ni reintento.",(unsigned long)e.code().value);r.error=s;
  }
 }catch(...){r.error=L"Pedido incompleto. Sin acción ni reintento.";}
 try{
  if(armed)clean=box.preserve(ticket.rec.photo,ticket.archive);
  else if(box.dirPin.h&&box.dirPin.h!=INVALID_HANDLE_VALUE)clean=box.empty();
  if(armed&&canRelease(intentAttempted||launched,terminal)&&clean)clean=ticket.archiveTicket(false);
  t.timeout=outcome==Why::cliTimeout;t.watchdog=outcome==Why::watchdog;t.cancelled=outcome==Why::cancelledLocal;
  t.blocked=!clean||!ticket.available();
  if(!clean)r.error=box.shareConflict()?L"Un archivo está retenido por otro proceso. Evidencia intacta; envíos bloqueados. Cerrá el lector por tu cuenta y revisá, sin reenviar.":L"No se pudo conservar la evidencia o hay archivos no reconocidos. Envíos bloqueados. Revisá LEEME.";
  else if(t.blocked&&armed)r.error+=registered?L" Sin efecto. Recibo pendiente. Consultá el paso de recuperación en LEEME.":L" Estado incierto. No vuelvas a enviar.";
  const bool live=active();
  t.discarded=!live;
  if(!offer(outcome,live&&terminal,!t.blocked&&r.error.empty(),registered)){
   r.result={};
   if(r.error.empty())r.error=L"Respuesta cancelada o vencida. Se descartó sin efecto.";
  }
 }catch(...){r.result={};r.error=L"No se confirmó el cierre del pedido. Sin acción.";t.blocked=true;}
 return r;
}
}
struct CanvasReply{paint12::Choice choice;std::string id;std::wstring problem;};
inline CanvasReply requestCanvas(const paint12::Pixels& data,const std::wstring& order,const std::string& n,
 Check valid,Check keepReceipt,std::function<void(std::string)> accepted,telemetry::Trace& trace)noexcept{
 if(data.size()!=paint12::N||paint12::intent(order).ink==paint12::Ink::none)
  return {{},{},L"Datos del lienzo fuera de contrato."};
 auto r=flow13::exchange(Purpose::canvas,order,n,valid,keepReceipt,accepted,[&](){
  return png(reinterpret_cast<BYTE const*>(data.data()),paint12::W,paint12::H);
 },trace);
 return {r.result.drawing,std::move(r.id),std::move(r.error)};
}
