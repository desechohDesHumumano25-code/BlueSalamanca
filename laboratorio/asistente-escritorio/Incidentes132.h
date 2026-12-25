#pragma once
namespace incident132{
using namespace exchangeTest;
using namespace flow13;
template<class F>bool attempt(F f){try{return f();}catch(...){return false;}}
template<class Emit>void tests(Emit check){
 auto h=std::string("== Task 123abc done in 2 min (lab)\n"),nonce=std::string(32,'a');
 auto parse=[&](std::string s,DWORD ec=0){return terminalHeader132(s,"123abc","lab",ec);};
 check(parse(h+"bad payload").linked&&parse(h).value==2&&parse(h).unit=='m'&&!parse(h,1).linked,"R132_exact_terminal_header_not_proposal");
 check(!parse("== Task 456abc done in 2 min (lab)\n").linked&&!parse("== Task 123abc done in 2 min (other)\n").linked&&!parse("text\n"+h).linked&&!parse("== Task 123abc done in -2 s (lab)\n").linked,"R132_foreign_embedded_malformed_header_never_releases");
 for(auto sim:{Sim::badNonce,Sim::badVersion,Sim::trailing,Sim::missing,Sim::consumed}){
  bool terminal=sim==Sim::badNonce||sim==Sim::badVersion||sim==Sim::trailing;
  bool good=attempt([&](){Area a;if(!a.init())return false;Observed s{};s.area=&a;s.nonce=guidNonce();s.kind=Purpose::launch;s.sim=sim;
   telemetry::Trace t;auto res=exchange(Purpose::launch,L"Abrí el Bloc",s.nonce,[](){return true;},[](){return true;},[&](auto id){s.registered=id;},[](){throw hresult_error(E_FAIL);return std::vector<BYTE>{};},t,Backend{&s});
   bool check0=!res.error.empty()&&res.result.c.rec==Rec::invalid&&s.sends==1&&s.waits==1&&t.blocked==!terminal&&t.reportedN==(terminal?1:-1);
   if(terminal)return check0&&a.end()&&plainFile(GetFileAttributesW((a.archive+L"\\Recibo-"+wide(s.nonce)+L"-finalizado.bs133").c_str()));
   s.recovery=true;
   return check0&&discardLateReceipt(Backend{&s})==15&&discardLateReceipt(Backend{&s},true,[](Record132 const&){return false;})==22&&
     plainFile(GetFileAttributesW(a.ticket.c_str()))&&discardLateReceipt(Backend{&s},true,[](Record132 const&){return true;})==0&&s.waits==2&&s.sends==1&&a.end()&&
     plainFile(GetFileAttributesW((a.archive+L"\\Recibo-"+wide(s.nonce)+L"-abandonado.bs133").c_str()));
  });
  const char* title=sim==Sim::badNonce?"R132_done_wrong_nonce_archived_no_offer":sim==Sim::badVersion?"R132_done_wrong_protocol_archived_no_offer":sim==Sim::trailing?"R132_done_extra_line_archived_no_offer":sim==Sim::missing?"R132_not_found_stays_blocked_until_explicit_abandon":"R132_consumed_stays_blocked_until_explicit_abandon";
  check(good,title);
 }
 check(attempt([&](){Area a;if(!a.init())return false;Observed s{};s.area=&a;s.nonce=guidNonce();s.kind=Purpose::action;Backend b{&s};
  {Pending p;b.locate(p);if(!p.create(Purpose::action,s.nonce))return false;}
  auto frozen=discardLateReceipt(b)==20&&discardLateReceipt(b,true,[](Record132 const&){return false;})==22;
  return frozen&&discardLateReceipt(b,true,[](Record132 const&){return true;})==0&&s.sends==0&&s.waits==0&&a.end();
 }),"R132_reservation_without_ID_never_infers_or_queries");
 check(attempt([&](){Area a;if(!a.init())return false;Observed s{};s.area=&a;s.nonce=guidNonce();s.kind=Purpose::launch;s.sim=Sim::delegateTimeout;Backend b{&s};
  telemetry::Trace t;auto r=exchange(s.kind,L"Abrí el Bloc",s.nonce,[](){return true;},[](){return true;},[&](auto id){s.registered=id;},[](){return std::vector<BYTE>{};},t,b);
  return t.watchdog&&!t.timeout&&t.blocked&&s.sends==1&&s.waits==0&&r.result.c.rec==Rec::invalid&&s.registered.empty()&&discardLateReceipt(b)==20&&
   discardLateReceipt(b,true,[](Record132 const& rec){return rec.id.empty()&&rec.purpose==Purpose::launch;})==0&&s.sends==1&&s.waits==0&&a.end();
 }),"R132_delegate_watchdog_before_ID_one_send_only_manual_abandon");
 for(int scenario=0;scenario<4;scenario++){
  check(attempt([&](){Area a;if(!a.init())return false;Observed s{};s.area=&a;s.nonce=guidNonce();s.kind=Purpose::question;Backend b{&s};
    std::wstring name=imageName(s.nonce)+(scenario==1?L".part":L""),path=(scenario==1?a.prepare:a.active)+L"\\"+name;
    {Pending p;b.locate(p);if(!p.create(s.kind,s.nonce))return false;
     WinHandle f(CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));BY_HANDLE_FILE_INFORMATION inf{};
     if(!labstore::plainIdentity(f.h,inf))return false;auto real=ObjectID132::from(inf);
     if(scenario==2)real.low^=1;
     if(!p.identify(real))return false;DWORD wrote{};if(!WriteFile(f.h,"synthetic",9,&wrote,nullptr)||wrote!=9||!FlushFileBuffers(f.h))return false;
     if(scenario==3){WinHandle x(CreateFileW((a.active+L"\\unexpected.fixture").c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));if(x.h==INVALID_HANDLE_VALUE)return false;}
    }
    auto rc=discardLateReceipt(b,true,[](Record132 const&){return true;});if(scenario>=2)return rc==21&&plainFile(GetFileAttributesW(path.c_str()))&&plainFile(GetFileAttributesW(a.ticket.c_str()))&&s.sends==0&&s.waits==0;
    return !rc&&s.sends==0&&s.waits==0&&plainFile(GetFileAttributesW((a.archive+L"\\"+name).c_str()))&&a.end();
  }),scenario==0?"R132_crash_owned_PNG_preserved":scenario==1?"R132_crash_owned_part_preserved":scenario==2?"R132_same_name_wrong_object_untouched":"R132_mixed_directory_nothing_moved");
 }
}
}
