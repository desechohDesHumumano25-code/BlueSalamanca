#pragma once
// No external process in this harness. Only our freshly won, exclusive temp directory is used.
namespace exchangeTest {
struct Area {
 std::wstring base,lab,active,ticket,archive,prepare;bool newBase=false,newLab=false,newActive=false;
 bool init(){
  wchar_t buf[MAX_PATH+1]{};auto len=GetTempPathW(MAX_PATH,buf);if(!len||len>=MAX_PATH)return false;
  base=std::wstring(buf)+L"BlueSalamanca-selftest-"+wide(guidNonce());
  if(!(newBase=!!CreateDirectoryW(base.c_str(),nullptr)))return false;
  lab=base+L"\\BridgeLab";active=lab+L"\\Actual";ticket=base+L"\\Pendiente.bs133";archive=base+L"\\Evidencia";prepare=base+L"\\Preparacion";if(!CreateDirectoryW(archive.c_str(),nullptr)||!CreateDirectoryW(prepare.c_str(),nullptr))return false;
  return (newLab=!!CreateDirectoryW(lab.c_str(),nullptr))&&(newActive=!!CreateDirectoryW(active.c_str(),nullptr));
 }
 bool end(){return newBase&&newLab&&newActive&&labstore::exactEntries(active,L"",false)&&labstore::exactEntries(prepare,L"",false)&&plainFile(GetFileAttributesW(ticket.c_str()))==false;}
 // All artifacts are synthetic and intentionally kept in this suite's exclusive temporary directory.
};
enum class Sim{normal,timeout,foreign,schema,badNonce,trailing,badVersion,consumed,missing,delegateTimeout};
struct Observed{
 std::string nonce,id="c0ffee",registered;Purpose kind;Sim sim=Sim::normal;Area* area;
 int captures=0,isolations=0,sends=0,waits=0;bool ok=true,live=true,recovery=false;
};
struct Backend {
 Observed* s;
 LocalCheck setup(){return {};}
 void locate(flow13::Pending& p){p.location=s->area->ticket;p.archive=s->area->archive;p.prepare=s->area->prepare;}
 void begin(RequestFolder& b,flow13::Pending& p,std::string const& n,Check consent,bool recovery=false){
  if(!consent()||n!=s->nonce)throw hresult_error(E_ACCESSDENIED);
  b.lab=s->area->lab;b.dir=s->area->active;b.prepare=s->area->prepare;b.file=imageName(n);locate(p);
  RequestFolder::pinDir(b.labPin,b.lab);RequestFolder::pinDir(b.dirPin,b.dir);RequestFolder::pinDir(b.prepPin,b.prepare);if(!recovery&&!b.empty())throw hresult_error(E_FAIL);
 }
 Output call(Operation op,std::string const& n,std::wstring const&,std::string const& id,LocalCheck const&,Check valid,Check keep={},Purpose p=Purpose::action,bool* launched=nullptr){
  Output o;o.ended=true;o.exitAt=telemetry::now();o.readAt=o.exitAt;o.exitCode=0;
  if(!valid()||n!=s->nonce||(keep&&!keep()))throw hresult_error(E_ACCESSDENIED);
  bool photo=!s->recovery&&s->kind!=Purpose::launch;
  s->ok&=labstore::exactEntries(s->area->active,photo?imageName(n):L"",false);
  if(op==Operation::gitIsolation){++s->isolations;o.exitCode=128;o.reason=Why::ok;o.text=report133::noRepoDiagnostic;return o;}
  if(op==Operation::delegate){++s->sends;s->ok&=!s->recovery&&p==s->kind&&id.empty()&&launched;
   // Read only this test harness's own fresh ticket to establish S is
   // flushed and visible BEFORE simulated CreateProcess.
   WinHandle rf(CreateFileW(s->area->ticket.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
   char wire[flow13::Record132::MaxSize]{};DWORD len{};flow13::Record132 rec{};
   if(rf.h==INVALID_HANDLE_VALUE||!ReadFile(rf.h,wire,sizeof(wire),&len,nullptr)||!flow13::Record132::parse({wire,len},rec)||!rec.sendIntent||!rec.id.empty()||rec.nonce!=n)throw hresult_error(E_FAIL);
   if(launched)*launched=true;if(s->sim==Sim::delegateTimeout){o.reason=Why::watchdog;o.exitCode=ERROR_CANCELLED;return o;}o.text="Started task "+s->id+" on Azul in "+utf8(s->area->lab)+".\nWait for it with: mock\n";return o;}
  ++s->waits;s->ok&=id==s->id&&(!s->registered.empty()||s->recovery);
  if(s->sim==Sim::timeout){o.text="Still running after 180 s: "+id+" (mock)\n";return o;}
  if(s->sim==Sim::consumed){o.text="No tasks to wait for.\n";return o;}
  if(s->sim==Sim::missing){o.text="No task "+id+".\n";return o;}
  std::string b;switch(s->kind){
   case Purpose::canvas:b="BS12|"+n+"|draw_line|100,130,350,300,blue";break;
   case Purpose::launch:b="BS10|"+n+"|open_app|notepad";break;
   case Purpose::digit:b="BS11|"+n+"|press_digit|7";break;
   case Purpose::question:case Purpose::calcQ:b="BS8|"+n+"|answer|42";break;
   default:b="BS5|"+n+"|write_test_text|NUBE-42";
  }
  if(s->sim==Sim::schema)b=b.substr(0,b.find('|',5)+1)+"invalid|-";
  if(s->sim==Sim::badNonce)b.replace(b.find('|')+1,32,std::string(32,'9'));
  if(s->sim==Sim::badVersion)b="BS99"+b.substr(b.find('|'));
  if(s->sim==Sim::trailing)b+="\nextra";
  o.text="== Task "+(s->sim==Sim::foreign?std::string("888888"):id)+" done in 1 s ("+utf8(s->area->lab)+")\nAzul's answer:\n"+b+"\n\n";return o;
 }
};
template<class Emit> unsigned run(Emit check){
 unsigned count=0;auto out=[&](bool ok,const char* s){++count;check(ok,s);};
 // WIC is used solely to encode a 2x2 synthetic bitmap, no HWND or device capture.
 auto init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
 struct Apt{bool uninit;~Apt(){if(uninit)CoUninitialize();}} apt{SUCCEEDED(init)};
 for(auto p:{Purpose::action,Purpose::question,Purpose::launch,Purpose::calcQ,Purpose::digit,Purpose::canvas}){
  bool pass=false;try{
   Area area;if(!area.init())throw hresult_error(E_FAIL);
   Observed s{};s.kind=p;s.nonce=guidNonce();s.area=&area;std::wstring order=p==Purpose::canvas?paint12::orders[0]:p==Purpose::launch?L"Abrí el Bloc":p==Purpose::digit?L"Pulsá el 7":p==Purpose::action?L"Escribí: NUBE-42":L"¿Qué ves?";
   telemetry::Trace t;auto r=flow13::exchange(p,order,s.nonce,[&](){return s.live;},[](){return true;},[&](auto id){s.registered=id;},[&](){
    ++s.captures;const BYTE test[16]={};return png(test,2,2);
   },t,Backend{&s});
   pass=r.error.empty()&&r.result.why==Why::ok&&s.sends==1&&s.waits==1&&s.isolations==1&&s.ok&&s.captures==(p!=Purpose::launch)&&r.id==s.id&&r.id==s.registered&&
    !t.blocked&&!t.timeout&&!t.discarded&&(!t.png==(p==Purpose::launch))&&t.waitStart&&t.proposal>=t.read&&t.read>=t.waitStart&&area.end();
  }catch(...){}
  const char* names[]={"X01_Bloc_end_to_end","X02_visual_Bloc_end_to_end","X03_text_only_no_image","X04_Calculator_visual_end_to_end","X05_Calculator_proposal_end_to_end","X06_canvas_end_to_end"};out(pass,names[unsigned(p)]);
 }
 bool timed=false,duplicate=false,foreign=false,recovered=false,dropped=false;
 try{
  Area area;if(!area.init())throw hresult_error(E_FAIL);
  Observed s{};s.kind=Purpose::action;s.nonce=guidNonce();s.area=&area;s.sim=Sim::timeout;
  auto go=[&](bool revoke,telemetry::Trace& t){
   return flow13::exchange(s.kind,L"Escribí: NUBE-42",s.nonce,[&](){return s.live;},[](){return true;},
    [&](auto id){s.registered=id;if(revoke)s.live=false;},[&](){++s.captures;const BYTE pixels[16]={};return png(pixels,2,2);},t,Backend{&s});
  };
  telemetry::Trace t;auto r=go(false,t);
  timed=t.blocked&&t.timeout&&!r.error.empty()&&r.result.c.rec==Rec::invalid&&s.sends==1&&labstore::exactEntries(area.active,L"",false);
  telemetry::Trace t2;auto rejected=go(false,t2);duplicate=t2.blocked&&!rejected.error.empty()&&s.sends==1&&s.captures==1;
  s.recovery=true;s.sim=Sim::foreign;foreign=flow13::discardLateReceipt(Backend{&s})==15&&s.sends==1&&s.waits==2;
  s.sim=Sim::normal;recovered=flow13::discardLateReceipt(Backend{&s})==0&&s.sends==1&&s.waits==3&&s.ok;
  s.recovery=false;s.nonce=guidNonce();s.registered.clear();telemetry::Trace t3;auto stale=go(true,t3);
  dropped=t3.discarded&&!t3.blocked&&!stale.error.empty()&&stale.result.c.rec==Rec::invalid&&s.sends==2&&s.waits==4&&s.ok&&area.end();
 }catch(...){}
 out(timed,"X07_timeout_keeps_private_ticket_disposes_only_synthetic_PNG");out(duplicate,"X08_blocked_ticket_never_delegates_again");
 out(foreign,"X09_recovery_foreign_ID_cannot_unlock");out(recovered,"X10_exact_late_receipt_discards_without_redelegate");out(dropped,"X11_revoked_after_acceptance_never_offers_action");
 return count;
}
}
