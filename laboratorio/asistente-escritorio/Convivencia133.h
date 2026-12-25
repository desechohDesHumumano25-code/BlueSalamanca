#pragma once
// Only this one initialized deployment. No probing sibling prototypes,
// older private paths, other users, processes, or external Bridge state.
// Cooperation excludes this deployment's other sessions; it does NOT
// certify system-wide exclusivity or a security sandbox.
namespace legacy133 {
enum class Reason{ok,location,layout};
struct Guard{
 labstore::ChainPin chain;WinHandle lab,active,preparation,evidence,traces;
 std::wstring base;Reason reason=Reason::location;bool ready=false;
 Reason acquire(std::wstring const& root) noexcept{try{
  if(ready||!base.empty())return reason=Reason::location;
  base=root;
  if(!chain.pin(base))return reason=Reason::location;
  if(!labstore::runtimeLayout(base)||!labstore::exactEntries(base+L"\\BridgeLab",L"Actual",true))return reason=Reason::layout;
  RequestFolder::pinDir(lab,base+L"\\BridgeLab");RequestFolder::pinDir(active,base+L"\\BridgeLab\\Actual");
  RequestFolder::pinDir(preparation,base+L"\\Preparacion");RequestFolder::pinDir(evidence,base+L"\\Evidencia");RequestFolder::pinDir(traces,base+L"\\Trazas");
  ready=true;return reason=Reason::ok;
 }catch(...){return reason=Reason::location;}}
 bool still()const noexcept{try{return ready&&labstore::runtimeLayout(base)&&labstore::exactEntries(base+L"\\BridgeLab",L"Actual",true);}catch(...){return false;}}
};
inline Guard held;
inline std::wstring message(){
 if(held.reason==Reason::layout)return L"El laboratorio contiene una estructura no reconocida. Conservá todo y revisá las instrucciones; sin envío.";
 if(held.reason==Reason::ok)return L"Esta instalación está ocupada o su candado no es verificable. Cerrá su otra sesión sin borrar archivos.";
 return L"Ejecutá el programa desde el laboratorio nuevo, inicializado expresamente fuera del código fuente. No muevas ni copies datos de versiones anteriores. Si hay duda, no envíes.";
}
}
