#pragma once
// A manual selection never launches, focuses, or closes anything. Only the documented local Calculator package.
namespace calc11 {
struct Bind { WinHandle proc; HWND frame{},core{}; DWORD pid{},tid{},host{},hostTid{}; FILETIME born{}; std::wstring full,path,bin; bool active{}; };
Bind binding;
struct Dpi{DPI_AWARENESS_CONTEXT previous=SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);~Dpi(){if(previous)SetThreadDpiAwarenessContext(previous);}};
enum class Scan{ok,query,badRow,tooMany,windowQuery,shape,identity,noVisible,ambiguous};
struct Diag {Scan state=Scan::query;HRESULT hr=E_FAIL;DWORD ids[16]{};unsigned processes{},matchingCore{},hidden{},visible{};DWORD selected{};bool identityOK{};};
bool containsPid(Diag const& d,DWORD pid){if(!pid)return false;for(unsigned i=0;i<d.processes;++i)if(d.ids[i]==pid)return true;return false;}
bool addPid(Diag& d,DWORD pid){if(!pid||containsPid(d,pid)){d.state=Scan::badRow;return false;}if(d.processes>=ARRAYSIZE(d.ids)){d.state=Scan::tooMany;return false;}d.ids[d.processes++]=pid;return true;}
// Bound only the enumeration phase, not COM ConnectServer/UI scheduling.
template<class Clock,class Fetch>bool enumerate133(Diag& d,Clock now,Fetch fetch){
 const auto begin=now();for(;;){const auto elapsed=now()-begin;if(elapsed>=2000)break;
  const auto slice=static_cast<LONG>((std::min)(uint64_t(400),uint64_t(2000-elapsed)));
  ULONG count=0;bool present=false;DWORD pid=0;
  d.hr=fetch(slice,count,present,pid);
  if(now()-begin>=2000)break;
  if(d.hr==WBEM_S_TIMEDOUT&&!count&&!present)continue;
  if(d.hr==WBEM_S_FALSE&&!count&&!present){d.hr=S_OK;d.state=Scan::ok;return true;}
  if(d.hr!=WBEM_S_NO_ERROR||count!=1||!present){if(SUCCEEDED(d.hr))d.hr=E_UNEXPECTED;return false;}
  if(!addPid(d,pid)){d.hr=E_UNEXPECTED;return false;}
 }
 d.hr=HRESULT_FROM_WIN32(ERROR_TIMEOUT);return false;
}

bool candidateProcesses(std::wstring const& binary,Diag& d){
 if(!calc10::knownExe(binary))return false;com_ptr<IWbemLocator> loc;
 if(FAILED(d.hr=CoCreateInstance(CLSID_WbemLocator,nullptr,CLSCTX_INPROC_SERVER,__uuidof(IWbemLocator),loc.put_void())))return false;
 calc10::BText ns(L"ROOT\\CIMV2"),lang(L"WQL"),filter(binary==L"CalculatorApp.exe"?L"SELECT ProcessId FROM Win32_Process WHERE Name = 'CalculatorApp.exe'":L"SELECT ProcessId FROM Win32_Process WHERE Name = 'Calculator.exe'");
 if(!ns.v||!lang.v||!filter.v){d.hr=E_OUTOFMEMORY;return false;}com_ptr<IWbemServices> svc;
 if(FAILED(d.hr=loc->ConnectServer(ns.v,nullptr,nullptr,nullptr,WBEM_FLAG_CONNECT_USE_MAX_WAIT,nullptr,nullptr,svc.put())))return false;
 if(FAILED(d.hr=CoSetProxyBlanket(svc.get(),RPC_C_AUTHN_WINNT,RPC_C_AUTHZ_NONE,nullptr,RPC_C_AUTHN_LEVEL_CALL,RPC_C_IMP_LEVEL_IMPERSONATE,nullptr,EOAC_NONE)))return false;
 com_ptr<IEnumWbemClassObject> found;if(FAILED(d.hr=svc->ExecQuery(lang.v,filter.v,WBEM_FLAG_FORWARD_ONLY|WBEM_FLAG_RETURN_IMMEDIATELY,nullptr,found.put())))return false;
 return enumerate133(d,[](){return GetTickCount64();},[&](LONG slice,ULONG& n,bool& has,DWORD& pid)->HRESULT{
  com_ptr<IWbemClassObject> one;const auto hr=found->Next(slice,1,one.put(),&n);has=bool(one);
  if(hr!=WBEM_S_NO_ERROR||n!=1||!has)return hr;
  VARIANT v;VariantInit(&v);const auto prop=one->Get(L"ProcessId",0,&v,nullptr,nullptr);
  if(SUCCEEDED(prop)&&(v.vt==VT_I4||v.vt==VT_UI4))pid=v.ulVal;
  VariantClear(&v);return FAILED(prop)?prop:hr;});
}
bool shape(HWND f,HWND c,DWORD p){DWORD pid{},mask=1;return f&&c&&p&&GetWindowThreadProcessId(c,&pid)&&pid==p&&clazz(f,L"ApplicationFrameWindow")&&clazz(c,L"Windows.UI.Core.CoreWindow")&&GetParent(c)==f&&GetAncestor(c,GA_ROOT)==f&&GetAncestor(f,GA_ROOT)==f&&!GetWindow(f,GW_OWNER)&&GetLastActivePopup(f)==f&&IsWindowEnabled(f)&&IsWindowVisible(f)&&!IsIconic(f)&&IsWindowVisible(c)&&SUCCEEDED(DwmGetWindowAttribute(f,DWMWA_CLOAKED,&mask,sizeof(mask)))&&!mask;}
bool exactlyVisible(unsigned validVisible,bool uncertain){return !uncertain&&validVisible==1;}
calc10::Pair uniqueWindows(std::wstring const& full,std::wstring const& bin,std::wstring const& path,Diag& d){
 if(!candidateProcesses(bin,d))return{};calc10::Pair selected;unsigned bounds=0;HWND f{};
 // Fixed native class filters only. Compare opaque HWND/PID until the PID matches the exact registered Calculator executable query.
 // Never read unrelated window captions, process names, executable paths, contents, or pixels.
 while((f=FindWindowExW(nullptr,f,L"ApplicationFrameWindow",nullptr))){if(++bounds>256){d.state=Scan::windowQuery;return{};}
 HWND c{};unsigned children=0;while((c=FindWindowExW(f,c,L"Windows.UI.Core.CoreWindow",nullptr))){
 if(++children>16){d.state=Scan::windowQuery;return{};}DWORD pid{};if(!GetWindowThreadProcessId(c,&pid)){d.state=Scan::windowQuery;return{};}if(!containsPid(d,pid))continue;++d.matchingCore;
 if(!IsWindowVisible(f)||IsIconic(f)||!IsWindowVisible(c)){++d.hidden;continue;}DWORD cloak{};d.hr=DwmGetWindowAttribute(f,DWMWA_CLOAKED,&cloak,sizeof(cloak));if(FAILED(d.hr)){d.state=Scan::windowQuery;return{};}if(cloak){++d.hidden;continue;}
 if(!shape(f,c,pid)){d.state=Scan::shape;return{};}
 WinHandle proc(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid));FILETIME born{},ex{},k{},u{};
 if(!proc.h||GetProcessId(proc.h)!=pid||WaitForSingleObject(proc.h,0)!=WAIT_TIMEOUT||!GetProcessTimes(proc.h,&born,&ex,&k,&u)||!calc10::processIdentity(proc.h,full)||!calc10::isRegisteredImage(proc.h,path)||!calc10::frameHost(f)){d.state=Scan::identity;return{};}
 d.identityOK=true;++d.visible;if(d.visible==1){selected={f,c};d.selected=pid;}else{d.state=Scan::ambiguous;return{};}
 }}
 if(!exactlyVisible(d.visible,false)){d.state=Scan::noVisible;return{};}d.state=Scan::ok;return selected;}
std::wstring detail(Diag const& d){switch(d.state){case Scan::query:return L"No se pudo consultar el ejecutable oficial por WMI ("+calc10::hex(d.hr)+L"). No es prueba de que Calculadora esté cerrada.";
 case Scan::badRow:case Scan::tooMany:return L"La lista de procesos del ejecutable oficial no pudo verificarse.";
 case Scan::windowQuery:return L"No se pudo verificar la visibilidad completa del marco nativo de Calculadora.";
 case Scan::shape:return L"Hay un marco visible, pero su topología o estado no admite una selección inequívoca.";
 case Scan::identity:return L"El marco visible o el proceso no pasó la verificación de paquete, AUMID, ejecutable o identidad nativa.";
 case Scan::ambiguous:return L"Hay más de una ventana visible y verificable de Calculadora. No se eligió ninguna.";
 case Scan::noVisible:return L"No se encontró un único marco de Calculadora visible, no minimizado y sin ocultar. Procesos coincidentes: "+std::to_wstring(d.processes)+L"; contenido nativo no visible: "+std::to_wstring(d.hidden)+L".";
 default:return L"Selección de ventana verificada.";}}
bool persisted(Bind const& b){if(!b.proc.h||!b.pid||WaitForSingleObject(b.proc.h,0)!=WAIT_TIMEOUT||GetProcessId(b.proc.h)!=b.pid||!shape(b.frame,b.core,b.pid))return false;
 DWORD fp{},cp{};FILETIME ct{},x{},k{},u{};return GetWindowThreadProcessId(b.frame,&fp)==b.hostTid&&fp==b.host&&GetWindowThreadProcessId(b.core,&cp)==b.tid&&cp==b.pid&&GetProcessTimes(b.proc.h,&ct,&x,&k,&u)&&CompareFileTime(&ct,&b.born)==0;}
struct Text{BSTR p{};~Text(){SysFreeString(p);}std::wstring_view view()const{return p?std::wstring_view(p,SysStringLen(p)):std::wstring_view{};}};
int number(std::wstring_view v){for(auto p:{std::wstring_view(L"Se muestra "),std::wstring_view(L"Display is "),std::wstring_view(L"La pantalla muestra ")})if(v.starts_with(p)){v.remove_prefix(p.size());break;}
 if(v.empty()||v.size()>2||(v.size()==2&&v[0]==L'0'))return -1;int x=0;for(auto c:v){if(c<L'0'||c>L'9')return -1;x=x*10+(c-L'0');}return x;}
com_ptr<IUIAutomationElement> uniqueElement(IUIAutomation2* u,IUIAutomationElement* root,PROPERTYID key,wchar_t const* needle){
 VARIANT v;VariantInit(&v);v.vt=VT_BSTR;v.bstrVal=SysAllocString(needle);if(!v.bstrVal)return{};com_ptr<IUIAutomationCondition> cond;auto hr=u->CreatePropertyCondition(key,v,cond.put());VariantClear(&v);if(FAILED(hr))return{};
 com_ptr<IUIAutomationElementArray> ar;if(FAILED(root->FindAll(TreeScope_Descendants,cond.get(),ar.put()))||!ar)return{};int n{};com_ptr<IUIAutomationElement> e;if(FAILED(ar->get_Length(&n))||n!=1||FAILED(ar->GetElement(0,e.put())))return{};return e;}
bool visibleNode(IUIAutomationElement* e,DWORD pid,RECT core,RECT& r){BOOL off=TRUE,sec=TRUE,on=FALSE;int p{};return e&&SUCCEEDED(e->get_CurrentProcessId(&p))&&p==int(pid)&&SUCCEEDED(e->get_CurrentIsOffscreen(&off))&&!off&&SUCCEEDED(e->get_CurrentIsPassword(&sec))&&!sec&&SUCCEEDED(e->get_CurrentIsEnabled(&on))&&on&&SUCCEEDED(e->get_CurrentBoundingRectangle(&r))&&inside11(r,core);}
constexpr wchar_t const* standardLabels[]={L"Modo de calculadora estándar",L"Standard Calculator mode",L"Estándar",L"Standard",L"Calculadora estándar",L"Standard Calculator"};
int labelCode(std::wstring_view s){for(size_t i=0;i<std::size(standardLabels);++i){auto p=std::wstring_view(standardLabels[i]);if(p.size()==s.size()&&CompareStringOrdinal(p.data(),int(p.size()),s.data(),int(s.size()),TRUE)==CSTR_EQUAL)return int(i+1);}return 0;}
bool acceptedHeader(std::wstring_view id,int count,int type,bool visible,std::wstring_view name){return id==L"Header"&&count==1&&type==UIA_TextControlTypeId&&visible&&labelCode(name)>0;}
bool standardHeader(IUIAutomation2* u,IUIAutomationElement* base,DWORD pid,RECT core){auto e=uniqueElement(u,base,UIA_AutomationIdPropertyId,L"Header");RECT r{};int type{};Text id,name;
 if(!e||!visibleNode(e.get(),pid,core,r)||FAILED(e->get_CurrentControlType(&type))||type!=UIA_TextControlTypeId||FAILED(e->get_CurrentAutomationId(&id.p))||id.view()!=L"Header"||FAILED(e->get_CurrentName(&name.p)))return false;
 return acceptedHeader(id.view(),1,type,true,name.view());}
bool policy(Purpose p,int n){return (p==Purpose::calcQ&&n>=10&&n<=99)||(p==Purpose::digit&&n==0);}
bool sameCrop(Crop11 const& a,Crop11 const& b){return a.frame&&a.frame==b.frame&&EqualRect(&a.outer,&b.outer)&&EqualRect(&a.dwm,&b.dwm)&&EqualRect(&a.display,&b.display);}
struct Screen{wchar_t const* stage=L"identidad de ventana";Crop11 crop{};int value=-1;RECT core{};com_ptr<IUIAutomationInvokePattern> invoke;};
struct Apartment11{HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);~Apartment11(){if(SUCCEEDED(hr))CoUninitialize();}bool ok()const{return SUCCEEDED(hr)||hr==RPC_E_CHANGED_MODE;}};
bool examine(Bind const& b,Screen& out,bool button=false,bool retainInvoke=false){Apartment11 apt;Dpi dpi;if(!apt.ok()||!dpi.previous||!persisted(b))return false;
 out.stage=L"proveedor UIA sin enfoque";com_ptr<IUIAutomation2> u;BOOL autoFocus=TRUE;if(FAILED(CoCreateInstance(CLSID_CUIAutomation8,nullptr,CLSCTX_INPROC_SERVER,__uuidof(IUIAutomation2),u.put_void()))||FAILED(u->put_AutoSetFocus(FALSE))||FAILED(u->get_AutoSetFocus(&autoFocus))||autoFocus||FAILED(u->put_ConnectionTimeout(900))||FAILED(u->put_TransactionTimeout(1200)))return false;
 out.stage=L"coordenadas y límites físicos";if(!GetWindowRect(b.core,&out.core)||!GetWindowRect(b.frame,&out.crop.outer)||FAILED(DwmGetWindowAttribute(b.frame,DWMWA_EXTENDED_FRAME_BOUNDS,&out.crop.dwm,sizeof(RECT))))return false;out.crop.frame=b.frame;
 out.stage=L"raíz UIA del proceso oficial";com_ptr<IUIAutomationElement> base;if(FAILED(u->ElementFromHandle(b.core,base.put()))||!base)return false;int pid{};UIA_HWND native{};
 if(FAILED(base->get_CurrentProcessId(&pid))||pid!=int(b.pid)||FAILED(base->get_CurrentNativeWindowHandle(&native))||HWND(native)!=b.core)return false;
 // Require the one verified, visible header element in this Calculator's own core; a menu item with a matching label cannot prove the mode.
 out.stage=L"Header de modo Estándar único y visible (ES/EN)";if(!standardHeader(u.get(),base.get(),b.pid,out.core))return false;
 out.stage=L"control de texto CalculatorResults único y visible";auto disp=uniqueElement(u.get(),base.get(),UIA_AutomationIdPropertyId,L"CalculatorResults");Text val;int type{};if(!disp||!visibleNode(disp.get(),b.pid,out.core,out.crop.display)||FAILED(disp->get_CurrentControlType(&type))||type!=UIA_TextControlTypeId||FAILED(disp->get_CurrentName(&val.p)))return false;
 out.stage=L"visor decimal simple de una o dos cifras, con rectángulo verificable";out.value=number(val.view());if(out.value<0||out.crop.display.bottom-out.crop.display.top>240)return false;
 if(button){out.stage=L"botón 7 único con patrón Invoke";auto d=uniqueElement(u.get(),base.get(),UIA_AutomationIdPropertyId,L"num7Button");RECT r{};Text nm;int t{};if(!d||!visibleNode(d.get(),b.pid,out.core,r)||FAILED(d->get_CurrentControlType(&t))||t!=UIA_ButtonControlTypeId||FAILED(d->get_CurrentName(&nm.p)))return false;
 if(nm.view()!=L"Siete"&&nm.view()!=L"siete"&&nm.view()!=L"Seven"&&nm.view()!=L"seven"&&nm.view()!=L"7")return false;
 if(FAILED(d->GetCurrentPatternAs(UIA_InvokePatternId,__uuidof(IUIAutomationInvokePattern),out.invoke.put_void()))||!out.invoke)return false;}
 if(!retainInvoke)out.invoke=nullptr;out.stage=L"revalidación de la ventana original";return persisted(b);}
bool identityNow(Bind const& b){if(!persisted(b))return false;Apartment11 apt;if(!apt.ok())return false;Diag diag;auto pair=uniqueWindows(b.full,b.bin,b.path,diag);return pair.frame==b.frame&&pair.core==b.core&&diag.selected==b.pid&&persisted(b);}
bool identify(Bind& b,std::wstring& reason){if(b.active)return false;Apartment11 a;if(!a.ok()||!classicWindows10()||!unelevated(GetCurrentProcess()))return false;
 reason=L"Paquete o ejecutable oficial no verificable.";if(!calc10::registered(b.full)||!calc10::entryExecutable(b.full,b.bin,b.path))return false;
 Diag diag;auto pair=uniqueWindows(b.full,b.bin,b.path,diag);if(!pair){reason=detail(diag);return false;}b.pid=diag.selected;
 reason=L"El proceso visible cambió durante la verificación. No se vinculó.";
 b.proc.close();b.proc.h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,b.pid);FILETIME x{},k{},u{};if(!b.proc.h||!GetProcessTimes(b.proc.h,&b.born,&x,&k,&u)||!calc10::processIdentity(b.proc.h,b.full)||!calc10::isRegisteredImage(b.proc.h,b.path))return false;
 b.frame=pair.frame;b.core=pair.core;b.hostTid=GetWindowThreadProcessId(b.frame,&b.host);DWORD pid{};b.tid=GetWindowThreadProcessId(b.core,&pid);if(pid!=b.pid)return false;
 return persisted(b);}
bool choose(std::wstring& reason){auto& b=binding;if(!identify(b,reason))return false;
 Screen screen;reason=L"No se verificó el visor en modo Estándar (ES/EN). Dejá la Calculadora visible en 0, con el menú cerrado.";if(!examine(b,screen)){reason=L"Selección rechazada en: "+std::wstring(screen.stage)+L". Sin captura ni envío.";return false;}if(screen.value!=0){reason=L"El visor debe estar en 0 para seleccionar. Pulsá C vos mismo.";return false;}if(!identityNow(b)){reason=L"Cambió la ventana entre la selección y su revalidación.";return false;}b.active=true;return true;}
int buttonLabel(std::wstring_view s){for(auto l:{L"7",L"Seven",L"Siete"})if(s.size()==wcslen(l)&&CompareStringOrdinal(s.data(),int(s.size()),l,-1,TRUE)==CSTR_EQUAL)return 1;return 0;}
int diagCount(IUIAutomation2* u,IUIAutomationElement* base,PROPERTYID key,wchar_t const* value,com_ptr<IUIAutomationElement>& picked){
 VARIANT v;VariantInit(&v);v.vt=VT_BSTR;v.bstrVal=SysAllocString(value);if(!v.bstrVal)return -1;com_ptr<IUIAutomationCondition> rule;auto hr=u->CreatePropertyCondition(key,v,rule.put());VariantClear(&v);if(FAILED(hr))return -1;
 com_ptr<IUIAutomationElementArray> hits;if(FAILED(base->FindAll(TreeScope_Descendants,rule.get(),hits.put()))||!hits)return -1;int n{};if(FAILED(hits->get_Length(&n))||n<0)return -1;if(n==1&&FAILED(hits->GetElement(0,picked.put())))return -1;return n;}
struct ReadMeta{std::wstring recognized;int count=-1,type=-1,label{},off=-1,bounded=-1,owner=-1,enabled=-1,invoke=-1;};
ReadMeta inspect(IUIAutomation2* u,IUIAutomationElement* base,PROPERTYID key,wchar_t const* needle,DWORD pid,RECT core,bool header,bool seven){
 ReadMeta m;com_ptr<IUIAutomationElement> e;m.count=diagCount(u,base,key,needle,e);if(!e||m.count!=1)return m;int p{};if(FAILED(e->get_CurrentProcessId(&p))||p!=int(pid)){m.owner=0;return m;}m.owner=1;
 BOOL off{},en{},pw=TRUE;RECT bounds{};e->get_CurrentControlType(&m.type);if(SUCCEEDED(e->get_CurrentIsOffscreen(&off)))m.off=int(off);if(SUCCEEDED(e->get_CurrentIsEnabled(&en)))m.enabled=int(en);
 if(SUCCEEDED(e->get_CurrentBoundingRectangle(&bounds)))m.bounded=inside11(bounds,core)?1:0;
 if(SUCCEEDED(e->get_CurrentIsPassword(&pw))&&!pw&&(header||seven)){Text value;if(SUCCEEDED(e->get_CurrentName(&value.p))){m.label=header?labelCode(value.view()):buttonLabel(value.view());if(m.label)m.recognized=std::wstring(value.view());}}
 if(seven){VARIANT v;VariantInit(&v);if(SUCCEEDED(e->GetCurrentPropertyValue(UIA_IsInvokePatternAvailablePropertyId,&v))&&v.vt==VT_BOOL)m.invoke=(v.boolVal==VARIANT_TRUE);VariantClear(&v);}return m;}
int metadataProbe(std::wstring& result){Apartment11 apt;Dpi dpi;Bind b;result=L"";if(!apt.ok()||!dpi.previous||!identify(b,result))return 8;
 com_ptr<IUIAutomation2> u;BOOL focus=TRUE;if(FAILED(CoCreateInstance(CLSID_CUIAutomation8,nullptr,CLSCTX_INPROC_SERVER,__uuidof(IUIAutomation2),u.put_void()))||FAILED(u->put_AutoSetFocus(FALSE))||FAILED(u->get_AutoSetFocus(&focus))||focus||FAILED(u->put_TransactionTimeout(1200))||FAILED(u->put_ConnectionTimeout(900))){result=L"Proveedor UIA no disponible sin enfoque.";return 8;}
 com_ptr<IUIAutomationElement> base;int p{};UIA_HWND hw{};RECT core{};if(FAILED(u->ElementFromHandle(b.core,base.put()))||!base||FAILED(base->get_CurrentProcessId(&p))||p!=int(b.pid)||FAILED(base->get_CurrentNativeWindowHandle(&hw))||HWND(hw)!=b.core||!GetWindowRect(b.core,&core)){result=L"Raíz UIA no verificada.";return 8;}
 result=L"Metadatos locales: ventana y raíz UIA oficiales, mismo proceso. count/type/onscreen/inside/enabled/owner; etiqueta sólo si reconocida; no se consulta el nombre del visor.\r\n";
 for(auto id:{L"Header",L"CalculatorResults",L"num7Button"}){bool disp=!wcscmp(id,L"CalculatorResults"),seven=!wcscmp(id,L"num7Button");auto m=inspect(u.get(),base.get(),UIA_AutomationIdPropertyId,id,b.pid,core,!disp&&!seven,seven);
 result+=std::wstring(id)+L": "+std::to_wstring(m.count)+L"/"+std::to_wstring(m.type)+L"/"+std::to_wstring(m.off<0?-1:!m.off)+L"/"+std::to_wstring(m.bounded)+L"/"+std::to_wstring(m.enabled)+L"/"+std::to_wstring(m.owner);
 if(!disp){result+=L"; etiqueta=";result+=m.label?m.recognized:L"no reconocida";}if(seven)result+=L"; Invoke disponible="+std::to_wstring(m.invoke);result+=L"\r\n";}
 bool mode=standardHeader(u.get(),base.get(),b.pid,core);result+=mode?L"Guardia de modo usada por la GUI: PASS. ":L"Guardia de modo usada por la GUI: FAIL. ";result+=L"Sin píxeles, lectura de valor, acción ni envío.";return mode?0:9;}
bool geometry(Crop11 const& crop){Dpi dpi;RECT r{},d{};return dpi.previous&&binding.active&&crop.frame==binding.frame&&persisted(binding)&&GetWindowRect(binding.frame,&r)&&SUCCEEDED(DwmGetWindowAttribute(binding.frame,DWMWA_EXTENDED_FRAME_BOUNDS,&d,sizeof(d)))&&EqualRect(&r,&crop.outer)&&EqualRect(&d,&crop.dwm);}
} // namespace calc11
