#pragma once
// Requires Operation, Output, Why, acceptedID, cleanLF. This layer validates only
// the bounded local helper report. It is NOT an OS/project sandbox.
namespace report133 {
inline constexpr std::string_view noRepoDiagnostic="fatal: not a git repository (or any of the parent directories): .git\n";
inline bool noRepo(Output const& o){
 std::string norm;
 // stderr is redirected to the bounded pipe for the Git probe ONLY.
 // Unknown fatal 128, translation, extra diagnostics, success in a repo, and
 // outputs interrupted before process exit and EOF all fail closed.
 return o.ended&&o.exitCode==128&&o.reason==Why::ok&&
        cleanLF(o.text,norm)&&norm==noRepoDiagnostic;
}
inline std::string confirmedDelegate(Output const& o,std::string const& cwd){
 // No candidate ID from partial output, nonzero exit, overflow, timeout or a
 // foreign project. Such a reservation remains uncertain until reviewed.
 return o.ended&&o.exitCode==0&&o.reason==Why::ok?acceptedID(o.text,cwd):std::string{};
}
inline Why delegateFailure(Output const& o){
 return o.reason!=Why::ok?o.reason:!o.ended?Why::readError:o.exitCode?Why::cliExit:Why::header;
}
inline constexpr wchar_t const* operationError(Operation op,Why why){
 if(why==Why::watchdog){
  if(op==Operation::delegate)return L"El ayudante local delegate superó su plazo de 20 s. No se determina el estado remoto.";
  if(op==Operation::gitIsolation)return L"La sonda local Git superó su plazo de 5 s.";
 }
 if(op!=Operation::wait){
  if(why==Why::cancelledLocal)return L"Se invalidó la espera del ayudante local.";
  if(why==Why::cliExit)return L"El ayudante local terminó con código de error.";
  if(why==Why::readError)return L"No se pudo verificar la salida completa del ayudante local.";
  if(why==Why::empty)return L"El ayudante local no entregó salida.";
  if(why==Why::header)return L"No se reconoció el recibo de aceptación completo.";
 }
 return whyText(why);
}
inline bool oneEnvelope(std::string_view report){
 std::string norm;
 if(!cleanLF(report,norm))return false;
 auto s=std::string_view(norm);auto first=s.find('\n');
 if(first==s.npos||!s.substr(0,first).starts_with("== Task "))return false;
 s.remove_prefix(first+1);
 bool hadAnswerHeader=false;
 while(!s.empty()){
  const auto e=s.find('\n');auto line=s.substr(0,e);
  while(!line.empty()&&(line.front()==' '||line.front()=='\t'))line.remove_prefix(1);
  // A second report/CLI state is contradictory, not a malformed proposal.
  // Fail closed on a duplicate even if its ID and cwd look identical.
  if(line.starts_with("== Task")||line.starts_with("Still running after ")||
     line.starts_with("No tasks to wait for.")||line.starts_with("No task "))return false;
  if(line.starts_with("Azul's answer:")){
   if(hadAnswerHeader)return false;
   hadAnswerHeader=true;
  }
  if(e==s.npos)break;s.remove_prefix(e+1);
 }
 return true;
}
}
