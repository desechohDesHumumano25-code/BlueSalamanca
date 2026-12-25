#pragma once
#include "PruebasInforme133.h"
#include "PruebasPropias133.h"
#include "EnsayoIntercambio.h"
#include "Incidentes132.h"
#include "Durable133Tests.h"
namespace tests13 {
int run(){
 int count=0,bad=0;
 auto print=[](std::string const& text){DWORD n{};WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),text.data(),DWORD(text.size()),&n,nullptr);};
 auto check=[&](bool ok,char const* label){++count;bad+=!ok;print(std::string(ok?"PASS ":"FAIL ")+label+"\r\n");};
 using namespace flow13;
 const std::string n(32,'a'), id="a13abc",cwd="lab";
 const std::wstring cmd=L"Por favor poné NUBE-42 en el Bloc";
 auto line=[&](std::string s){return lineSchema("BS5|"+n+"|write_test_text|"+s,n,cmd);};
 check(line("NUBE-42").rec==Rec::write&&line("NUBE").rec==Rec::invalid&&line("42").rec==Rec::invalid,"BS13_no_substring");
 check(line("Bloc").rec==Rec::invalid&&line("pon").rec==Rec::invalid,"BS13_no_command_fragment");
 check(localIntent(L"Escribí: MAR-33").text==L"MAR-33"&&localIntent(L"Escribí \"NUBE-42\"").text==L"NUBE-42","BS13_test_literals");
 check(localIntent(L"Escribí NUBE y cerrá el Bloc").rec==Rec::invalid&&localIntent(L"No cierres el Bloc").rec==Rec::invalid,"BS13_ambiguous_and_negative");
 check(localIntent(L"cerrá mi otra ventana").rec==Rec::invalid&&localIntent(L"cerrá el Bloc").rec==Rec::close,"BS13_exact_close_only");
 check(cliArgs(Operation::delegate,n,L"Escribí sk-test","").empty()&&cliArgs(Operation::delegate,n,L"cmd.exe","").empty(),"BS13_no_free_command_or_known_secret");
 check(until(300,800)==800&&until(100,40000)==30100&&until(100,100)==0,"BS13_consent_never_extends_request");
 check(permit(true,false,false,99,100)&&!permit(true,false,false,100,100),"BS13_boundary_equality_stale");
 check(!permit(true,true,false,1,100)&&!permit(true,false,true,1,100)&&!permit(false,false,false,1,100),"BS13_close_revoke_generation");
 Target t{};t.pid=123;t.tid=12;t.root=HWND(1);t.edit=HWND(2);t.clean=true;t.born={1,1};
 Outgoing o{};o.gen=5;o.target=t;o.order=cmd;o.id=id;o.nonce=n;o.expire=300;
 Proposal p{{Op::write,L"NUBE-42"},t,5,300};
 check(boundCommand(p,o,n,id)&&!validProposal(p,t,5,300,true),"BS13_expiry_at_final_dispatch");
 check(!boundCommand(p,o,n,"aa1234")&&!boundCommand(p,o,std::string(32,'b'),id),"BS13_exact_nonce_id_at_dispatch");
 p.cmd.val=L"NUBE";check(!boundCommand(p,o,n,id),"BS13_forged_local_echo");
 p.cmd.val=L"NUBE-42";p.until=301;check(!boundCommand(p,o,n,id),"BS13_altered_deadline");
 p.until=300;o.purpose=Purpose::question;check(!boundCommand(p,o,n,id),"BS13_question_never_becomes_action");
 check(unsafeEffect(true,false,false)&&unsafeEffect(true,true,true)&&!unsafeEffect(true,true,false)&&!unsafeEffect(false,false,true),"BS13_dispatched_uncertain_is_locked");
 const auto raw="== Task "+id+" done in 9 s (lab)\nAzul's answer:\nBS5|"+n+"|write_test_text|NUBE-42\n\n";
 auto d=classifyWait(raw,id,n,cwd,cmd);
 check(d.why==Why::ok&&offer(d.why,true,true,true),"BS13_receipt_and_live_consent");
 auto late=[&](bool active,bool revoked,bool closed,int stamp){return offer(d.why,permit(active,revoked,closed,stamp,100),true,true);};
 check(!late(true,true,false,99)&&!late(true,false,true,99)&&!late(false,false,false,99)&&!late(true,false,false,100),"BS13_valid_reply_after_revoke_close_cancel_expiry");
 check(!offer(Why::ok,true,false,true)&&!offer(Why::ok,true,true,false),"BS13_no_offer_on_cleanup_or_registration_error");
 check(!canRelease(true,false),"BS132_unproven_completion_keeps_reservation");
 check(canRelease(false,false)&&canRelease(true,true)&&!offer(Why::schema,true,true,true),"BS132_terminal_header_separate_from_proposal");
 auto lateWait=classifyWait(raw,id,n,cwd,L"");
 check(lateWait.why==Why::schema&&terminalHeader132(raw,id,cwd,0).linked&&lateWait.c.rec==Rec::invalid,"BS132_late_discard_without_authority");
 Record132 jr{};auto base=Record132::seal("","B1332"+n), intent=base+Record132::seal(base,"S"), key=intent+Record132::seal(intent,"J"+id);
 check(Record132::parse(key,jr)&&jr.nonce==n&&jr.id==id&&jr.purpose==Purpose::launch,"BS132_recovery_binding");
 check(!Record132::parse(key+"X",jr)&&!Record132::parse("B1320"+n+"J../aaa",jr)&&Record132::parse(base,jr)&&!jr.sendIntent&&jr.id.empty(),"BS132_incomplete_never_invents_ID");
 auto art="== Task "+id+" done in 8 s (lab)\nAzul's answer:\nBS12|"+n+"|draw_line|100,130,350,300,blue\n\n";
 check(classifyWait(art,id,n,cwd,cmd).why==Why::version&&canvasWait(raw,id,n,cwd,paint12::orders[0]).why==Why::version,"BS13_no_protocol_crossover");
 check(canvasArgs(Operation::delegate,n,paint12::orders[0],"")[6]==folder(n)&&folder(n)==labRoot()+L"BridgeLab","BS13_canvas_and_desktop_share_one_cwd");
 const auto empty=telemetry::ms(500,0,1000);
 check(empty.empty()&&telemetry::ms(500,499,1000).empty()&&telemetry::ms(500,511,1000)=="11.000","BS13_monotonic_missing_not_zero");
 telemetry::Trace z;z.local=std::string(32,'f');z.mode="consulta";z.click=100;z.waitExit=245;z.read=250;z.proposal=260;z.received=265;z.visible=275;z.displayed=true;
 auto csv=telemetry::csv(z,1000,false);
 check(csv.find("145.000,150.000,160.000,165.000,175.000")!=std::string::npos&&csv.find(id)==csv.npos&&csv.find(n)==csv.npos,"BS13_anonymous_local_stage_offsets");
 z.mode="private";check(telemetry::csv(z,1000,false).empty(),"BS13_trace_rejects_user_text");
 check(voice7::phrase(voice7::Phrase::write,L"MAR-33").find(L"MAR-33")!=std::wstring::npos&&voice7::phrase(voice7::Phrase::write,L"texto sin límite").find(L"texto sin límite")==std::wstring::npos&&voice7::phrase(voice7::Phrase::visualAnswer,L"X|Y").empty()&&voice7::phrase(voice7::Phrase::visualAnswer,L"sk-Secreto").empty(),"BS13_no_raw_narration");
 exchangeTest::run(check);
 telemetry::telemetry132Tests(check);
 calcmetric::tests(check);
 incident132::tests(check);
 durable133::tests(check);
  report133::tests(check);own133::tests(check);
 print("TOTAL "+std::to_string(count-bad)+"/"+std::to_string(count)+" PASS; cross-module and mocked exchange, synthetic filesystem only.\r\n");return bad?1:0;
}
}
