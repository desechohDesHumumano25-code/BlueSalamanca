#pragma once
// Include only for the anonymous, local, pure mock self-tests after Reserva132.
namespace report133 {
template<class Emit> unsigned tests(Emit check){
 unsigned count=0;
 auto out=[&](bool ok,char const* name){++count;check(ok,name);};
 Output g;g.ended=true;g.exitCode=128;g.reason=Why::ok;
 g.text=noRepoDiagnostic;
 out(noRepo(g),"R133_01_exact_Git_C_locale_no_repo");
 g.text="fatal: cannot change to 'fixture'\n";
 out(!noRepo(g),"R133_02_Git_other_128_never_authorizes");
 g.text="fatal: not a git repository (or any of the parent directories): .git\r\n";
 out(noRepo(g),"R133_03_Git_CRLF_accepted");
 g.text.clear();g.reason=Why::empty;
 out(!noRepo(g),"R133_04_Git_128_empty_is_not_proof");
 g.text=noRepoDiagnostic;g.text+="warning: unexpected diagnostic\n";g.reason=Why::ok;
 out(!noRepo(g),"R133_05_Git_extra_output_fails_closed");
 g.text="true\n";g.exitCode=0;
 out(!noRepo(g),"R133_06_Git_inside_worktree_not_isolated");
 const std::string id="c0ffee",cwd="lab",nonce(32,'a');
 Output d;d.ended=true;d.exitCode=0;d.reason=Why::ok;
 d.text="Started task "+id+" on Azul in "+cwd+".\nWait for it with: mock\n";
 out(confirmedDelegate(d,cwd)==id,"R133_07_exact_delegate_receipt_only");
 auto receipt=d.text;d.text="Started task "+id+" on Azul in "+cwd+".\n";d.reason=Why::watchdog;
 out(confirmedDelegate(d,cwd).empty()&&delegateFailure(d)==Why::watchdog,"R133_08_header_then_stall_no_candidate_id");
 d.text=receipt;d.reason=Why::oversize;
 out(confirmedDelegate(d,cwd).empty(),"R133_09_complete_looking_prefix_overflow_no_id");
 d.reason=Why::ok;d.ended=false;
 out(confirmedDelegate(d,cwd).empty(),"R133_10_complete_looking_prefix_no_exit_no_id");
 auto head="== Task "+id+" done in 1 s ("+cwd+")\n";
 auto malformed=head+"Azul's answer:\nBS5|"+std::string(32,'b')+"|bogus|-\n\n";
 out(flow13::terminalHeader132(malformed,id,cwd,0).linked&&classifyWait(malformed,id,nonce,cwd,L"Escribí: NUBE-42").why!=Why::ok,
     "R133_11_single_terminal_bad_nonce_discard_no_proposal");
 auto second="== Task cafeee done in 1 s ("+cwd+")\nAzul's answer:\nBS5|"+nonce+"|write_test_text|NUBE-42\n\n";
 out(!flow13::terminalHeader132(malformed+second,id,cwd,0).linked,"R133_12_mixed_foreign_terminal_no_release");
 out(!flow13::terminalHeader132(malformed+malformed,id,cwd,0).linked,"R133_13_repeated_same_terminal_no_release");
 out(!flow13::terminalHeader132(malformed+"Still running after 180 s: "+id+" ("+cwd+")\n",id,cwd,0).linked,
     "R133_14_done_plus_running_contradicts_no_release");
 out(!flow13::terminalHeader132(malformed+"No task "+id+".\n",id,cwd,0).linked&&!flow13::terminalHeader132(malformed+"No tasks to wait for.\n",id,cwd,0).linked,
     "R133_15_done_plus_absent_or_consumed_no_release");
 out(!flow13::terminalHeader132("== Task "+id+" failed in 1 s ("+cwd+")\n",id,cwd,0).linked,
     "R133_16_no_invented_failed_report_contract");
 out(!flow13::terminalHeader132("== Task "+id+" done in 1.2 s ("+cwd+")\n",id,cwd,0).linked,
     "R133_17_no_invented_duration_format");
 out(std::wstring_view(operationError(Operation::delegate,Why::watchdog)).find(L"20 s")!=std::wstring_view::npos&&
     std::wstring_view(operationError(Operation::gitIsolation,Why::watchdog)).find(L"5 s")!=std::wstring_view::npos&&
     std::wstring_view(operationError(Operation::wait,Why::watchdog)).find(L"195 s")!=std::wstring_view::npos,
     "R133_18_operation_specific_watchdog_messages");
 return count;
}
}
