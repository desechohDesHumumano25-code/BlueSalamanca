// BlueSalamanca V0.13.4 - one session, one local target, one pending proposal.
// Explicit one-shot WGC + fixed Bridge proposal + separate local confirmation; no desktop input or general remote control.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <roapi.h>
#include <oleacc.h>
#include <uiautomation.h>
#include <winrt/base.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cwctype>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <mutex>
#include <windowsx.h>
#include "Lienzo.h"
#include "BlocDePrueba.h"
using namespace winrt;
#include "PropuestaBridge.h"
#include "Telemetria.h"
#include "Intercambio.h"
#include "Efecto134.h"
#include "VozLocal.h"
enum class Op{none,write,close};
struct Command{Op op=Op::none;std::wstring val;};
bool permittedText(std::wstring_view v){if(v.empty()||v.size()>80)return false;bool visible=false;
 for(wchar_t ch:v){if(ch<32||ch==127||ch==0x7f||(ch>=0x80&&ch<=0x9f)||(ch>=0x200b&&ch<=0x200f)||(ch>=0x2028&&ch<=0x202e)||(ch>=0x2060&&ch<=0x206f)||(ch>=0xd800&&ch<=0xdfff)||ch==0xfeff)return false;if(!iswspace(ch))visible=true;}return visible;}
Command parse(std::wstring_view line){if(line==L"cerrá el Bloc"||line==L"cerra el Bloc")return{Op::close,{}};
 for(auto pre:{std::wstring_view(L"escribí: "),std::wstring_view(L"escribi: ")})if(line.starts_with(pre)){auto s=line.substr(pre.size());if(permittedText(s))return{Op::write,std::wstring(s)};break;}return{};}
enum class Phase{initial,binding,ready,requesting,proposed,running,draining,revoked,finished,openProposed,opening};
struct Target{DWORD pid{},tid{};FILETIME born{};HWND root{},edit{};RECT rr{},er{};bool clean=false;DWORD chars{},lines{};bool dirty=false;};
bool identity(Target const& a,Target const& b){return a.pid&&a.tid&&a.root&&a.edit&&a.pid==b.pid&&a.tid==b.tid&&a.root==b.root&&a.edit==b.edit&&
 (a.born.dwHighDateTime||a.born.dwLowDateTime)&&CompareFileTime(&a.born,&b.born)==0;}
bool sameSnapshot(Target const& a,Target const& b){return identity(a,b)&&a.clean&&b.clean&&EqualRect(&a.rr,&b.rr)&&EqualRect(&a.er,&b.er);}
bool allowBlank(bool untitledNoStar,DWORD n,DWORD lines,bool dirty){return untitledNoStar&&n==0&&lines==1&&!dirty;}
bool target(Target& t){if(!owned.bound||!structure(owned.root,owned.edit)||!captionOK(owned.root,true))return false;
 t.pid=owned.pid;t.tid=owned.tid;t.born=owned.born;t.root=owned.root;t.edit=owned.edit;
 if(!GetWindowRect(t.root,&t.rr)||!GetWindowRect(t.edit,&t.er)||IsRectEmpty(&t.rr)||IsRectEmpty(&t.er))return false;
 DWORD chars{},lines{};DWORD_PTR modified=1;if(!lengthAndLines(t.edit,chars,lines)||!SendMessageTimeoutW(t.edit,EM_GETMODIFY,0,0,SMTO_BLOCK|SMTO_ABORTIFHUNG,180,&modified))return false;
 t.chars=chars;t.lines=lines;t.dirty=modified!=0;t.clean=allowBlank(captionOK(t.root,false),chars,lines,modified!=0);return true;}
bool questionDocument(Target const& t){return t.lines==1&&t.chars<=128&&(t.clean||(t.dirty&&t.chars>0));}
bool requestStamp(Purpose p,Target const& a,Target const& b){if(p==Purpose::action)return sameSnapshot(a,b);
 return questionDocument(a)&&questionDocument(b)&&identity(a,b)&&a.clean==b.clean&&a.chars==b.chars&&a.lines==b.lines&&a.dirty==b.dirty&&EqualRect(&a.rr,&b.rr)&&EqualRect(&a.er,&b.er);}
bool qPermit(bool active,bool ownFocus,bool approved,bool pending,bool revoked){return active&&ownFocus&&approved&&!pending&&!revoked;}
struct Proposal{Command cmd;Target stamp;uint64_t revision{},until{},operation{};};
bool validProposal(Proposal const& p,Target const& t,uint64_t revision,uint64_t now,bool foreground){
 return p.cmd.op!=Op::none&&p.revision==revision&&now<p.until&&foreground&&sameSnapshot(p.stamp,t);}
constexpr wchar_t WC[]=L"BlueSalamanca.V0_13_4.LocalPanel";
enum ID{Open=120,Input,Propose,Confirm,Cancel,Revoke,ModeText,ModeVoice,ModeBoth,TryVoice,OpenChat,ChatInput,ChatConsent,ChatAsk,ChatCancel,StartMark,StopMark,AskOpen,PickCalc,ChatSeven,GoCanvas,ConsentPhoto};constexpr UINT_PTR BindTimer=15,TtlTimer=16,WaitIndicator=17,EffectTimer=18;
constexpr UINT ChangedMsg=WM_APP+41,ResultMsg=WM_APP+42,RemoteMsg=WM_APP+43,JobMsg=WM_APP+44;
bool calcMode=false; HWND pickCalc{},chatSeven{};
HWND goCanvas{},approvePhoto{};bool switchCanvas=false;
bool checkedPhoto(){return approvePhoto&&SendMessageW(approvePhoto,BM_GETCHECK,0,0)==BST_CHECKED;}
void resetPhoto(){if(approvePhoto)SendMessageW(approvePhoto,BM_SETCHECK,BST_UNCHECKED,0);}
std::atomic<bool> remoteReady{false},effectReady{false};
fx134::Operation effectOp; WinHandle effectWorker;
HWND panel{},openBtn{},inp{},propose{},confirm{},cancelBtn{},revokeBtn{},status{};
HINSTANCE instance{};Phase phase=Phase::initial;Proposal pending{};uint64_t bindingAt{};

using Timing=telemetry::Trace;
int64_t clockSoft()noexcept{LARGE_INTEGER t{};return QueryPerformanceCounter(&t)?t.QuadPart:0;}
double deltaMs(int64_t start,int64_t end,int64_t f){return start>0&&end>=start&&f>0?double(end-start)*1000./double(f):-1.;}
std::wstring lag(int64_t start,int64_t end,int64_t f){auto ms=deltaMs(start,end,f);if(ms<0)return L"—";wchar_t b[40]{};swprintf_s(b,L"%.1f",ms);return b;}
Timing shown{},previous{};HWND timesLabel{};
void showTiming(){if(!timesLabel)return;LARGE_INTEGER f{};QueryPerformanceFrequency(&f);
 auto row=[&](Timing const& v){return L"clic→cuadro "+lag(v.click,v.frame,f.QuadPart)+L" | cuadro→PNG "+lag(v.frame,v.png,f.QuadPart)+
  L" | PNG→aceptado "+lag(v.png,v.accepted,f.QuadPart)+L" | aceptado→parseo "+lag(v.accepted,v.proposal,f.QuadPart)+
  L"\r\nclic→parseo "+lag(v.click,v.proposal,f.QuadPart)+L" | confirmar→efecto verificado "+lag(v.confirm,v.verified,f.QuadPart);};
 std::wstring info=L"Milisegundos locales · — sin muestra · ID "+wide(shown.local.substr(0,8))+L" · clic→estado visible "+lag(shown.click,shown.visible,f.QuadPart)+L"\r\n";
 info+=L"Actual: "+row(shown);if(previous.click)info+=L"\r\nAnterior: "+row(previous);if(shown.mode=="siete"||shown.mode=="visor")info+=L"\r\n"+calcmetric::summary(shown.calc,f.QuadPart);SetWindowTextW(timesLabel,info.c_str());}
struct Outgoing{Purpose purpose=Purpose::action;Phase restore=Phase::initial;uint64_t gen{},expire{};std::string nonce,id;std::wstring order;int64_t click{};Timing trace;Target target;Crop11 clip{};int display=-1;};
struct RemoteResult{Purpose purpose=Purpose::action;Timing timing;Choice choice;std::string nonce,id;std::wstring msg;};RemoteResult remoteBox;
Outgoing outgoing;bool remoteBusy=false,closing=false;SRWLOCK remoteLock=SRWLOCK_INIT;std::string boundNonce,boundID;std::atomic<ULONGLONG> waitBegan{0};
std::atomic<uint64_t> revision{1};std::atomic<bool> spent{false};std::atomic<bool> withdrawn{false};
constexpr wchar_t ChatClass[]=L"BlueSalamanca.V0_13_4.Chat";
HWND chat{},chatInput{},chatConsent{},chatAsk{},chatCancel{},chatStatus{},chatAnswer{},openChatBtn{};
bool chatChecked(){return chatConsent&&SendMessageW(chatConsent,BM_GETCHECK,0,0)==BST_CHECKED;}
void chatControls(){bool free=phase==Phase::ready&&!remoteBusy&&!withdrawn.load()&&!closing;
 if(chatInput)EnableWindow(chatInput,free);
 if(chatConsent)EnableWindow(chatConsent,free);
 if(chatSeven)EnableWindow(chatSeven,calcMode&&free&&chatChecked());
 if(chatAsk)EnableWindow(chatAsk,free&&chatChecked());
 if(chatCancel)EnableWindow(chatCancel,remoteBusy&&phase==Phase::requesting&&(visualQuestion(outgoing.purpose)||outgoing.purpose==Purpose::digit)&&outgoing.gen==revision.load());}
void chatMsg(std::wstring const& s){if(chatStatus)SetWindowTextW(chatStatus,s.c_str());}
void clearAnswer(){if(chatAnswer)SetWindowTextW(chatAnswer,L"");}
void stat(std::wstring const& s){if(status)SetWindowTextW(status,s.c_str());
 if(chatStatus&&(visualQuestion(outgoing.purpose)||outgoing.purpose==Purpose::digit))chatMsg(s);}

voice7::Mode voiceMode=voice7::Mode::txt;
HWND selectTxt{},selectVoice{},selectBoth{},tryVoice{},voiceDiag{},voiceCaption{};
std::wstring captionSafe;
void voiceButtons(){if(selectTxt)SendMessageW(selectTxt,BM_SETCHECK,voiceMode==voice7::Mode::txt?BST_CHECKED:BST_UNCHECKED,0);
 if(selectVoice)SendMessageW(selectVoice,BM_SETCHECK,voiceMode==voice7::Mode::voice?BST_CHECKED:BST_UNCHECKED,0);
 if(selectBoth)SendMessageW(selectBoth,BM_SETCHECK,voiceMode==voice7::Mode::both?BST_CHECKED:BST_UNCHECKED,0);
 if(tryVoice)EnableWindow(tryVoice,voice7::audio(voiceMode)&&!withdrawn.load()&&!closing);}
void quietVoice(){voice7::silence();clearAnswer();captionSafe.clear();if(voiceCaption)SetWindowTextW(voiceCaption,L"");}
void selectMode(voice7::Mode m){voice7::silence();captionSafe.clear();if(voiceCaption)SetWindowTextW(voiceCaption,L"");voiceMode=m;voiceButtons();
 if(voiceDiag)SetWindowTextW(voiceDiag,voice7::audio(m)?L"Voz local. Respuestas visuales validadas del laboratorio y avisos breves. No se lee la salida del Bridge.":L"Sin sonido. La respuesta y la confirmación siguen a la vista.");}
void textFallback(HRESULT hr){voice7::silence();voiceMode=voice7::resolveFailure(voiceMode,true);voiceButtons();
 wchar_t line[180]{};swprintf_s(line,L"No se pudo usar Microsoft Helena o la salida de audio (0x%08lX). Seguís en texto.",static_cast<unsigned long>(hr));
 if(voiceDiag)SetWindowTextW(voiceDiag,line);if(voiceCaption)SetWindowTextW(voiceCaption,captionSafe.c_str());}
void narrate(voice7::Phrase what,std::wstring_view code={}){
 if(closing||withdrawn.load()||what==voice7::Phrase::none)return;
 captionSafe=voice7::phrase(what,code);if(voiceCaption)SetWindowTextW(voiceCaption,voice7::caption(voiceMode)?captionSafe.c_str():L"");
 if(voice7::audio(voiceMode)&&!voice7::queue(panel,voiceMode,what,(what==voice7::Phrase::visualAnswer||what==voice7::Phrase::write)?code:std::wstring_view{}))textFallback(E_FAIL);}
#include "MarcaEditor.h"
#include "AperturaLocal.h"
#include "VisorCalculadora.h"
struct LaunchOffer{Rec app=Rec::invalid;std::string nonce,id;uint64_t gen{},until{};};LaunchOffer launchOffer;
HWND askOpen{};constexpr bool calcBusy=false; // No packaged app activation in this build.
Phase afterLaunch(){return withdrawn.load()?Phase::revoked:outgoing.restore;}
bool mayAskApp(Phase p){return p==Phase::initial||p==Phase::ready;}
bool validOpen(LaunchOffer const& offer,Outgoing const& request,uint64_t now,uint64_t gen,bool explicitClick,bool focus){
 return request.purpose==Purpose::launch&&explicitClick&&focus&&offer.gen==gen&&request.gen==gen&&now<offer.until&&now<request.expire&&
  asciiHex(offer.nonce,32)&&offer.nonce==request.nonce&&asciiHex(offer.id,6)&&offer.id==request.id&&allowedApp(offer.app)&&offer.app==launchIntent(request.order);}
void buttons(){mark9::enable();chatControls();if(calcMode&&mark9::startButton)EnableWindow(mark9::startButton,FALSE);if(openChatBtn)EnableWindow(openChatBtn,!closing&&!withdrawn.load());
 bool ready=phase==Phase::ready;
 if(pickCalc)EnableWindow(pickCalc,phase==Phase::initial&&!calcMode&&!owned.used&&!remoteBusy&&!calcBusy&&!withdrawn.load()&&!closing);
 if(askOpen)EnableWindow(askOpen,!calcMode&&mayAskApp(phase)&&!remoteBusy&&!calcBusy&&!withdrawn.load()&&!closing);
 if(openBtn)EnableWindow(openBtn,phase==Phase::initial&&!owned.used);
 if(inp)EnableWindow(inp,phase==Phase::initial||ready||phase==Phase::proposed||phase==Phase::openProposed||phase==Phase::requesting);
 if(goCanvas)EnableWindow(goCanvas,phase==Phase::initial&&!remoteBusy&&!closing&&!withdrawn.load()&&!owned.used&&!calcMode);
 bool canSend=ready&&!calcMode&&!remoteBusy&&!closing&&!withdrawn.load();
 if(approvePhoto)EnableWindow(approvePhoto,canSend);
 if(propose)EnableWindow(propose,canSend&&checkedPhoto());
 if(confirm){EnableWindow(confirm,phase==Phase::proposed||phase==Phase::openProposed);if(phase!=Phase::proposed&&phase!=Phase::openProposed)SetWindowTextW(confirm,L"3. Confirmar una vez");}
 if(cancelBtn)EnableWindow(cancelBtn,phase==Phase::proposed||phase==Phase::openProposed||(phase==Phase::requesting&&revision.load()==outgoing.gen));
 if(revokeBtn)EnableWindow(revokeBtn,!withdrawn.load()&&(phase==Phase::binding||ready||phase==Phase::requesting||phase==Phase::proposed||phase==Phase::openProposed||phase==Phase::opening||phase==Phase::running));
 if(panel)InvalidateRect(panel,nullptr,TRUE);}
constexpr DWORD events[]={EVENT_SYSTEM_MOVESIZESTART,EVENT_SYSTEM_MINIMIZESTART,EVENT_OBJECT_HIDE,EVENT_OBJECT_DESTROY,EVENT_OBJECT_LOCATIONCHANGE,EVENT_OBJECT_NAMECHANGE,EVENT_OBJECT_VALUECHANGE};
HWINEVENTHOOK hooks[sizeof(events)/sizeof(events[0])]{};
bool relevant(DWORD e,bool root,bool edit,LONG obj,LONG child){
 if(!(root||edit)||child!=CHILDID_SELF||obj==OBJID_CARET||obj==OBJID_CURSOR)return false;
 if(e==EVENT_SYSTEM_MOVESIZESTART||e==EVENT_SYSTEM_MINIMIZESTART)return root;
 if(obj!=OBJID_WINDOW&&obj!=OBJID_CLIENT)return false;
 return e==EVENT_OBJECT_HIDE||e==EVENT_OBJECT_DESTROY||e==EVENT_OBJECT_LOCATIONCHANGE||e==EVENT_OBJECT_NAMECHANGE||(edit&&e==EVENT_OBJECT_VALUECHANGE);}
void CALLBACK scoped(HWINEVENTHOOK hook,DWORD e,HWND h,LONG obj,LONG child,DWORD tid,DWORD){
 if(!hook||tid!=owned.tid||!h||!relevant(e,h==owned.root,h==owned.edit,obj,child))return;
 bool live=false;for(auto x:hooks)if(x==hook)live=true;if(!live)return;
 if(effectOp.active())effectOp.revoke(effectOp.id());++revision;if(phase==Phase::proposed||phase==Phase::requesting)PostMessageW(panel,ChangedMsg,0,0);}
HWINEVENTHOOK calcHooks[14]{};
void CALLBACK calcEvent(HWINEVENTHOOK hk,DWORD e,HWND w,LONG obj,LONG child,DWORD,DWORD){
 if(!hk||!w||(w!=calc11::binding.frame&&w!=calc11::binding.core)||obj==OBJID_CURSOR||obj==OBJID_CARET)return;
 bool known=false;for(auto x:calcHooks)if(hk==x)known=true;if(!known)return;
 if(e==EVENT_OBJECT_LOCATIONCHANGE&&(child!=CHILDID_SELF||(obj!=OBJID_WINDOW&&obj!=OBJID_CLIENT)))return;
 if((e==EVENT_OBJECT_HIDE||e==EVENT_OBJECT_DESTROY)&&(child!=CHILDID_SELF||obj!=OBJID_WINDOW))return;
 if(effectOp.active())effectOp.revoke(effectOp.id());++revision;PostMessageW(panel,ChangedMsg,0,0);}
void unhook(){for(auto& h:calcHooks){if(h)UnhookWinEvent(h);h=nullptr;}for(auto& h:hooks){if(h)UnhookWinEvent(h);h=nullptr;}}
bool armCalc(){auto& b=calc11::binding;if(!b.active||!calc11::persisted(b))return false;int i=0;
 for(auto p:{std::pair{b.host,b.hostTid},std::pair{b.pid,b.tid}})for(auto e:events){if(!p.first||!p.second||i>=14){unhook();return false;}
 calcHooks[i]=SetWinEventHook(e,e,nullptr,calcEvent,p.first,p.second,WINEVENT_OUTOFCONTEXT);if(!calcHooks[i++]){unhook();return false;}}return true;}
bool arm(){if(!alive()||!owned.pid||!owned.tid)return false;for(size_t i=0;i<sizeof(events)/sizeof(events[0]);++i){
 hooks[i]=SetWinEventHook(events[i],events[i],nullptr,scoped,owned.pid,owned.tid,WINEVENT_OUTOFCONTEXT);
 if(!hooks[i]){unhook();return false;}}return true;}
void invalidate(std::wstring const& why){quietVoice();++revision;KillTimer(panel,TtlTimer);unhook();pending={};
 if(phase==Phase::proposed)phase=Phase::ready;buttons();stat(why);}
struct Sample{bool focOK=false,posOK=false;HWND fg{},focus{};POINT pt{};};
Sample sample(){Sample s;s.fg=GetForegroundWindow();GUITHREADINFO gi{sizeof(gi)};
 if(s.fg&&GetGUIThreadInfo(0,&gi)&&s.fg==GetForegroundWindow()){s.focOK=true;s.focus=gi.hwndFocus;}
 s.posOK=GetCursorPos(&s.pt)!=FALSE;return s;}
bool matchesFocus(Sample a,Sample b){return a.focOK&&b.focOK&&a.fg==b.fg&&a.focus==b.focus;}
bool matchesCursor(Sample a,Sample b){return a.posOK&&b.posOK&&a.pt.x==b.pt.x&&a.pt.y==b.pt.y;}
std::wstring evidence(Sample a,Sample b){std::wstring f=!a.focOK||!b.focOK?L"no medido":(matchesFocus(a,b)?L"igual":L"distinto");
 std::wstring c=!a.posOK||!b.posOK?L"no medido":(matchesCursor(a,b)?L"igual":L"distinto");
 return L"\r\nMuestras antes/después: foco "+f+L"; cursor "+c+L". No excluyen cambios intermedios.";}
bool claim(std::atomic<bool>& used){bool expected=false;return used.compare_exchange_strong(expected,true);}
struct Result{std::wstring msg;bool ended=false,lock=false;int64_t verified{};uint64_t operation{},returnedAt{};calcmetric::Metrics calc{};};
// Local CAS grants one call; it does not prove delivery to the provider.
SRWLOCK mailboxLock=SRWLOCK_INIT;Result mailbox{};
bool boundCommand(Proposal const& p,Outgoing const& req,std::string const& n,std::string const& id){
 if(req.purpose!=Purpose::action||req.gen!=p.revision||p.until>req.expire||
    req.id!=id||req.nonce!=n||!asciiHex(id,6)||!asciiHex(n,32)||!sameSnapshot(p.stamp,req.target))return false;
 auto action=localIntent(req.order);
 return (p.cmd.op==Op::write&&action.rec==Rec::write&&action.text==p.cmd.val)||
        (p.cmd.op==Op::close&&action.rec==Rec::close&&p.cmd.val.empty());
}
bool pre(Proposal const& p){Target t{};return !withdrawn.load()&&boundCommand(p,outgoing,boundNonce,boundID)&&target(t)&&validProposal(p,t,revision.load(),GetTickCount64(),GetForegroundWindow()==panel);}
bool stillOwned(Proposal const& p){return p.stamp.pid==owned.pid&&p.stamp.root==owned.root&&p.stamp.edit==owned.edit&&
 CompareFileTime(&p.stamp.born,&owned.born)==0&&structure(owned.root,owned.edit)&&captionOK(owned.root,true);}
struct BStr{BSTR value{};explicit BStr(std::wstring const& s):value(SysAllocStringLen(s.data(),UINT(s.size()))){if(!value)throw hresult_error(E_OUTOFMEMORY);}~BStr(){SysFreeString(value);}};
bool advertised(IUIAutomationElement* e,PROPERTYID key){VARIANT v{};check_hresult(e->GetCurrentPropertyValue(key,&v));bool yes=v.vt==VT_BOOL&&v.boolVal==VARIANT_TRUE;VariantClear(&v);return yes;}
bool emptyText(IUIAutomationTextPattern* t){com_ptr<IUIAutomationTextRange> r;check_hresult(t->get_DocumentRange(r.put()));if(!r)return false;
 int delta=1;check_hresult(r->CompareEndpoints(TextPatternRangeEndpoint_Start,r.get(),TextPatternRangeEndpoint_End,&delta));return delta==0;}
bool equalsText(IUIAutomationTextPattern* t,BSTR expected){com_ptr<IUIAutomationTextRange> range,hit;check_hresult(t->get_DocumentRange(range.put()));if(!range)return false;
 check_hresult(range->FindText(expected,FALSE,FALSE,hit.put()));if(!hit)return false;int first=1,last=1;
 check_hresult(hit->CompareEndpoints(TextPatternRangeEndpoint_Start,range.get(),TextPatternRangeEndpoint_Start,&first));
 check_hresult(hit->CompareEndpoints(TextPatternRangeEndpoint_End,range.get(),TextPatternRangeEndpoint_End,&last));return !first&&!last;}
bool supportsLegacy(DWORD role,DWORD state){return role==ROLE_SYSTEM_TEXT&&(state&STATE_SYSTEM_FOCUSABLE)&&!(state&(STATE_SYSTEM_READONLY|STATE_SYSTEM_PROTECTED|STATE_SYSTEM_UNAVAILABLE|STATE_SYSTEM_INVISIBLE|STATE_SYSTEM_OFFSCREEN));}
bool uiaIdentity(bool pid,bool hwnd,int kind,BOOL pwd,BOOL enabled){return pid&&hwnd&&(kind==UIA_EditControlTypeId||kind==UIA_DocumentControlTypeId)&&!pwd&&enabled;}
Result semanticWrite(Proposal const& p){
 Result out;if(!pre(p))return{L"Propuesta no vigente. No se escribió nada."};
 com_ptr<IUIAutomation2> u;check_hresult(CoCreateInstance(CLSID_CUIAutomation8,nullptr,CLSCTX_INPROC_SERVER,__uuidof(IUIAutomation2),u.put_void()));check_hresult(u->put_AutoSetFocus(FALSE));
 BOOL focused=TRUE;check_hresult(u->get_AutoSetFocus(&focused));if(focused)return{L"No se puede desactivar el enfoque UIA: sin acción."};
 check_hresult(u->put_ConnectionTimeout(1200));check_hresult(u->put_TransactionTimeout(1500));
 com_ptr<IUIAutomationElement> el;check_hresult(u->ElementFromHandle(owned.edit,el.put()));int pid{},kind{};UIA_HWND hwnd{};BOOL pwd=TRUE,en=FALSE;
 check_hresult(el->get_CurrentProcessId(&pid));check_hresult(el->get_CurrentNativeWindowHandle(&hwnd));check_hresult(el->get_CurrentControlType(&kind));check_hresult(el->get_CurrentIsPassword(&pwd));check_hresult(el->get_CurrentIsEnabled(&en));
 if(!uiaIdentity(pid==int(owned.pid),HWND(hwnd)==owned.edit,kind,pwd,en)||!advertised(el.get(),UIA_IsTextPatternAvailablePropertyId))return{L"Identidad o lectura UIA no verificable. Sin acción."};
 com_ptr<IUIAutomationTextPattern> txt;check_hresult(el->GetCurrentPatternAs(UIA_TextPatternId,__uuidof(IUIAutomationTextPattern),txt.put_void()));
 if(!txt||!emptyText(txt.get()))return{L"El editor no está vacío. No se reemplazó nada."};
 com_ptr<IUIAutomationValuePattern> val;com_ptr<IUIAutomationLegacyIAccessiblePattern> legacy;
 if(advertised(el.get(),UIA_IsValuePatternAvailablePropertyId)){check_hresult(el->GetCurrentPatternAs(UIA_ValuePatternId,__uuidof(IUIAutomationValuePattern),val.put_void()));
 BOOL ro=TRUE;if(!val)return{L"Proveedor no disponible; sin acción."};check_hresult(val->get_CurrentIsReadOnly(&ro));if(ro)return{L"Editor de solo lectura; sin acción."};}
 else if(advertised(el.get(),UIA_IsLegacyIAccessiblePatternAvailablePropertyId)){check_hresult(el->GetCurrentPatternAs(UIA_LegacyIAccessiblePatternId,__uuidof(IUIAutomationLegacyIAccessiblePattern),legacy.put_void()));
 DWORD role{},state{};if(!legacy)return{L"Sin proveedor de edición semántica."};check_hresult(legacy->get_CurrentRole(&role));check_hresult(legacy->get_CurrentState(&state));if(!supportsLegacy(role,state))return{L"Proveedor de texto no apto; sin acción."};}
 else return{L"No hay método semántico compatible. No se simularon teclas."};
 BStr wanted(p.cmd.val);
 // No atomic CAS exists on the external provider. Fail closed on observed changes,
 // check UI/native emptiness immediately before one call, and never replay.
 if(!emptyText(txt.get())||!pre(p))return{L"Revisión, contenido, foco o ventana cambiaron: sin escritura."};
 auto before=sample();if(!before.focOK||before.fg!=panel||!IsChild(panel,before.focus)||withdrawn.load()||revision.load()!=p.revision||GetTickCount64()>=p.until||!claim(spent))return{L"No se confirmó foco o permiso actual. Sin escritura."};
 if(!effectOp.issue(p.operation,GetTickCount64()))return{L"Permiso retirado antes de autorizar la llamada. Sin escritura."};HRESULT hr=val?val->SetValue(wanted.value):legacy->SetValue(wanted.value);auto after=sample();
 if(FAILED(hr)||!stillOwned(p))return{L"Escritura solicitada una vez, resultado incierto. No se reintentará."+evidence(before,after),false,true};
 DWORD n{},lines{};if(!lengthAndLines(owned.edit,n,lines)||n!=p.cmd.val.size()||lines!=1||!equalsText(txt.get(),wanted.value))
 return{L"Hubo una solicitud, pero no se confirmó el texto exacto. Sin reintento."+evidence(before,after),false,true};
 return{L"Escritura verificada: el texto completo coincide con la propuesta. Método: "+std::wstring(val?L"UIA ValuePattern.":L"UIA LegacyIAccessible.")+evidence(before,after),false,false,clockSoft()};}
Result closeBlank(Proposal const& p){if(!pre(p))return{L"Cierre bloqueado: ventana distinta, modificada, no vacía, vencida o sin foco del panel."};
 auto before=sample();if(!before.focOK||before.fg!=panel||!IsChild(panel,before.focus)||withdrawn.load()||revision.load()!=p.revision||GetTickCount64()>=p.until||!claim(spent))return{L"Permiso actual no verificable. Sin cierre."};
 if(!effectOp.issue(p.operation,GetTickCount64()))return{L"Permiso retirado antes de autorizar la llamada. Sin cierre."};if(!PostMessageW(p.stamp.root,WM_CLOSE,0,0))return{L"Windows no aceptó la solicitud de cierre. No se reintentará."+evidence(before,sample()),false,true};
 DWORD wr=WaitForSingleObject(owned.handle,2200);auto after=sample();
 if(wr==WAIT_OBJECT_0||!IsWindow(p.stamp.root)||!ours(p.stamp.root))return{L"Cierre verificado: la ventana original ya no existe."+evidence(before,after),true,false,clockSoft()};
 return{L"Cierre solicitado una vez, no confirmado. Si aparece un diálogo, resolvelo vos. No se descarta ni se fuerza nada."+evidence(before,after),false,true};}
DWORD WINAPI worker(void* data)noexcept{std::unique_ptr<Proposal> p(static_cast<Proposal*>(data));Result out;
 HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);try{if(FAILED(hr))throw hresult_error(hr);out=p->cmd.op==Op::write?semanticWrite(*p):closeBlank(*p);}
 catch(...){const bool committed=effectOp.issued(p->operation);out={committed?L"Llamada autorizada; resultado incierto. No se reintentará.":L"No se pudo verificar el proveedor. Sin acción.",false,committed};}
 out.operation=p->operation;if(SUCCEEDED(hr))CoUninitialize();out.returnedAt=GetTickCount64();AcquireSRWLockExclusive(&mailboxLock);mailbox=std::move(out);ReleaseSRWLockExclusive(&mailboxLock);effectReady=true;PostMessageW(panel,ResultMsg,0,0);return 0;}

// This drawing is a schematic *inside the controller*, never a desktop pointer.
void draw(HWND h){PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT border{16,258,336,367};FillRect(dc,&border,GetSysColorBrush(COLOR_WINDOW));FrameRect(dc,&border,GetSysColorBrush(COLOR_WINDOWFRAME));
 if(calcMode){SetBkMode(dc,TRANSPARENT);DrawTextW(dc,L"Calculadora seleccionada\nModo Estándar · sólo visor\nAcción disponible en 0 · pulsar 7",-1,&border,DT_CENTER|DT_WORDBREAK);EndPaint(h,&ps);return;}
 SetBkMode(dc,TRANSPARENT);TextOutW(dc,24,264,L"Bloc de prueba (esquema)",lstrlenW(L"Bloc de prueba (esquema)"));
 RECT ed{28,291,324,356},x{301,261,329,286};FrameRect(dc,&ed,GetSysColorBrush(COLOR_GRAYTEXT));FrameRect(dc,&x,GetSysColorBrush(COLOR_GRAYTEXT));
 DrawTextW(dc,L"X",-1,&x,DT_CENTER|DT_VCENTER|DT_SINGLELINE);DrawTextW(dc,L"Editor",-1,&ed,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
 if(phase==Phase::proposed||phase==Phase::running){RECT r=pending.cmd.op==Op::write?ed:x;HPEN pen=CreatePen(PS_SOLID,3,RGB(0,125,80));auto old=SelectObject(dc,pen);auto br=SelectObject(dc,GetStockObject(NULL_BRUSH));Rectangle(dc,r.left,r.top,r.right,r.bottom);SelectObject(dc,br);SelectObject(dc,old);DeleteObject(pen);}
 EndPaint(h,&ps);}
HWND control(HWND p,wchar_t const* cls,wchar_t const* text,DWORD style,int x,int y,int w,int h,int id=0){
 auto r=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,x,y,w,h,p,reinterpret_cast<HMENU>(INT_PTR(id)),instance,nullptr);
 if(r)SendMessageW(r,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),TRUE);return r;}
void openLab(){if(calcMode||phase!=Phase::initial||owned.used)return;
 if(!startNotepad()){phase=Phase::finished;buttons();stat(L"No se verificó un nuevo Bloc clásico de Windows 10 sin elevar. No se buscó otro destino.");return;}
 phase=Phase::binding;bindingAt=GetTickCount64();if(!SetTimer(panel,BindTimer,100,nullptr)){phase=Phase::finished;stat(L"No se pudo validar el Bloc. No se acciona.");}
 else stat(L"Abrí sólo el Bloc nuevo de laboratorio. Esperá a LISTO; dejá el Bloc vacío.");buttons();}
void bindTick(){if(phase!=Phase::binding){KillTimer(panel,BindTimer);return;}
 if(!alive()||GetTickCount64()-bindingAt>7000){KillTimer(panel,BindTimer);phase=Phase::finished;if(outgoing.purpose==Purpose::launch&&shown.confirm)telemetry::effect(shown,false);buttons();stat(L"No se verificó un único Bloc nuevo, editable y vacío. Estado incierto. No se vuelve a abrir.");return;}
 if(!bindNewBlank())return;KillTimer(panel,BindTimer);phase=Phase::ready;buttons();wchar_t msg[310]{};
 if(outgoing.purpose==Purpose::launch&&shown.confirm){shown.verified=clockSoft();telemetry::effect(shown,true);showTiming();swprintf_s(msg,L"Apertura verificada: nuevo Bloc vacío y visible (PID %lu), ventana y editor vinculados. Sin captura.",owned.pid);stat(msg);narrate(voice7::Phrase::openedNote);return;}
 swprintf_s(msg,L"LISTO · Bloc vacío verificado (PID %lu). Para una orden dejalo vacío. Para una consulta escribí una línea inventada en el Bloc y abrí «Charla visual».",owned.pid);stat(msg);}
bool calcStamp(Outgoing const& r,calcmetric::Metrics& metrics,calcmetric::Phase stage,bool needButton=false){return calcmetric::measure(metrics,stage,[&](){calc11::Screen s;return calcPurpose(r.purpose)&&calc11::identityNow(calc11::binding)&&calc11::examine(calc11::binding,s,needButton)&&s.value==r.display&&calc11::policy(r.purpose,s.value)&&calc11::sameCrop(r.clip,s.crop);});}
bool liveRequest(Outgoing const& req){if(!flow13::permit(revision.load()==req.gen,withdrawn.load(),false,GetTickCount64(),req.expire))return false;if(calcPurpose(req.purpose))return calc11::geometry(req.clip);if(req.purpose==Purpose::launch)return allowedApp(launchIntent(req.order));Target t{};return target(t)&&requestStamp(req.purpose,req.target,t);}

void waitingStatus(){
 if(phase!=Phase::requesting||outgoing.gen!=revision.load())return;
 const auto start=waitBegan.load();
 const auto age=start?(GetTickCount64()-start)/1000:0;
 auto msg=L"Pedido "+wide(outgoing.trace.local.substr(0,8))+L" · ";
 if(!start)msg+=L"Preparando el pedido y verificando permisos…";
 else if(age<BridgeWaitSeconds)msg+=L"Aceptado. Esperando respuesta de Azul · "+std::to_wstring(age)+L" s de hasta 180 s.";
 else msg+=L"Finalizando la consulta local. El límite de espera es de 195 s.";
 stat(msg+L" No se aplicó ninguna acción. Podés cancelar.");
}
DWORD WINAPI remoteWork(void* pp)noexcept{
 std::unique_ptr<Outgoing> req(static_cast<Outgoing*>(pp));RemoteResult result{};
 result.purpose=req->purpose;result.nonce=req->nonce;result.timing=req->trace;
 FrameProbe diag;bool capturing=false;
 HRESULT hr=RoInitialize(RO_INIT_SINGLETHREADED);
 try{
  check_hresult(hr);
  auto valid=[&](){return liveRequest(*req)&&(!calcPurpose(req->purpose)||calcStamp(*req,result.timing.calc,calcmetric::Phase::remoteStamp))&&liveRequest(*req);};
  auto keep=[&](){return GetTickCount64()<req->expire;};
  auto accept=[&](std::string id){
   auto token=req->nonce;
   AcquireSRWLockExclusive(&remoteLock);boundNonce=std::move(token);boundID=std::move(id);ReleaseSRWLockExclusive(&remoteLock);
   waitBegan.store(GetTickCount64());PostMessageW(panel,JobMsg,0,0);
  };
  auto photo=[&](){
   capturing=true;
   std::vector<BYTE> bytes;try{bytes=captureOne(req->target.root,req->click,[&](){return liveRequest(*req);},diag,calcPurpose(req->purpose)?&req->clip:nullptr);}catch(hresult_error const& e){result.msg=diag.message(e.code().value);throw;}
   capturing=false;result.timing.frame=diag.received;return bytes;
  };
  auto r=flow13::exchange(req->purpose,req->order,req->nonce,valid,keep,accept,photo,result.timing);
  result.id=std::move(r.id);result.choice=std::move(r.result.c);
  if(result.msg.empty())result.msg=std::move(r.error);
  if(capturing)result.msg=L"Falló la captura de ventana. "+result.msg;
 }catch(...){result.msg=L"No se pudo preparar el encargo. Sin acción.";}
 if(SUCCEEDED(hr))RoUninitialize();
 AcquireSRWLockExclusive(&remoteLock);remoteBox=std::move(result);ReleaseSRWLockExclusive(&remoteLock);
 remoteReady=true;PostMessageW(panel,RemoteMsg,0,0);return 0;
}
void abandonRemote(wchar_t const* message){if(!remoteBusy||phase!=Phase::requesting)return;quietVoice();KillTimer(panel,WaitIndicator);++revision;pending={};unhook();buttons();stat(message);}
void makeProposal(Purpose purpose=Purpose::action){const auto clicked=clockSoft();const bool c=calcPurpose(purpose),q=visualQuestion(purpose)||purpose==Purpose::digit,launch=purpose==Purpose::launch;if(calcMode!=c)return;const Phase was=phase;
 if((launch?!mayAskApp(phase):phase!=Phase::ready)||remoteBusy||calcBusy||withdrawn.load()||closing)return;
 if(q){if(!qPermit(chat&&IsWindowVisible(chat),GetForegroundWindow()==chat,chatChecked(),remoteBusy,withdrawn.load()))return;}
 else if(GetForegroundWindow()!=panel||(!launch&&(!checkedPhoto()||GetFocus()!=propose)))return;
 if(mark9::session.armed)mark9::stop(L"Marca apagada antes de capturar. La foto no incluye la flecha.");
 auto report=[&](std::wstring const& msg){stat(msg);if(q)chatMsg(msg);};
 quietVoice();wchar_t buf[155]{};auto n=GetWindowTextW(q?chatInput:inp,buf,155);
 std::wstring order=purpose==Purpose::digit?L"Pulsá el 7":std::wstring(buf,n);SecureZeroMemory(buf,sizeof(buf));if(!orderOK(order)||looksSecret(order)){report(L"Usá una pregunta u orden corta de laboratorio: 3–140 caracteres, en español, sin rutas, códigos de programa ni datos privados.");return;}
 if(purpose==Purpose::action&&localIntent(order).rec==Rec::invalid){report(L"Usá «Escribí: NUBE-42» o «Cerrá el Bloc». El texto de prueba debe ser inequívoco. Sin envío.");return;}
 if(launch&&launchIntent(order)==Rec::openCalc){report(L"Abrí manualmente la Calculadora y elegí «Seleccionar Calculadora».");return;}
 if(launch&&!allowedApp(launchIntent(order))){report(L"Para abrir sin foto escribí «Abrí el Bloc de notas». Otros programas, rutas y argumentos no están permitidos.");return;}
 if(launch&&launchIntent(order)==Rec::openNote&&owned.used){report(L"Esta sesión ya usó su Bloc de prueba. No se envió ni abrió otro.");return;}
 calcmetric::Metrics initialCalc{};calc11::Screen snap;Target t{};if(c){if(!calcmetric::measure(initialCalc,calcmetric::Phase::initial,[&](){return calc11::identityNow(calc11::binding)&&calc11::examine(calc11::binding,snap,purpose==Purpose::digit)&&calc11::policy(purpose,snap.value);})){report(purpose==Purpose::digit?L"Para pulsar 7: visor en 0, modo Estándar y botón 7 único con Invoke. No se envió nada.":L"Para preguntar: dejá un número inventado de DOS cifras en el visor de la Calculadora original, visible en modo Estándar. No se envió nada.");return;}t.root=calc11::binding.frame;}
 if(!launch&&!c&&(!target(t)||(q?!questionDocument(t):!t.clean))){report(q?L"Necesitás el Bloc nuevo visible, sin guardar, con una sola línea de hasta 128 caracteres inventados (o vacío). No se envió.":L"Para dar una orden, el Bloc original debe estar visible y vacío, sin cambios. No se envió nada.");return;}
 try{Outgoing r{};r.purpose=purpose;r.restore=was;if(c){r.clip=snap.crop;r.display=snap.value;}r.trace=telemetry::begin(c?(q&&purpose==Purpose::digit?"siete":"visor"):(launch?"apertura":q?"consulta":"bloc"));r.trace.calc=initialCalc;r.click=clicked;r.trace.click=clicked;r.gen=++revision;r.target=t;r.order=order;r.nonce=guidNonce();r.expire=GetTickCount64()+RequestTotalLimit;
 if(!launch&&!(c?armCalc():arm())){report(L"No se pueden vigilar cambios de esta ventana durante la propuesta. No se envió.");return;}
 if(q&&chatConsent)SendMessageW(chatConsent,BM_SETCHECK,BST_UNCHECKED,0);resetPhoto();outgoing=r;
 if(!liveRequest(r)){unhook();buttons();report(L"El Bloc cambió antes de empezar. No se envió.");return;}if(shown.click)previous=shown;shown=r.trace;remoteReady=false;showTiming();waitBegan.store(0);AcquireSRWLockExclusive(&remoteLock);boundNonce.clear();boundID.clear();ReleaseSRWLockExclusive(&remoteLock);remoteBusy=true;phase=Phase::requesting;auto copy=std::make_unique<Outgoing>(r);auto raw=copy.release();
 HANDLE th=CreateThread(nullptr,0,remoteWork,raw,0,nullptr);if(!th){delete raw;remoteBusy=false;phase=was;unhook();buttons();stat(L"No se pudo iniciar la solicitud. No hubo envío.");return;}
 CloseHandle(th);buttons();if(!SetTimer(panel,WaitIndicator,1000,nullptr)){abandonRemote(L"Sin reloj local. Se descarta la respuesta.");return;}if(c){report(purpose==Purpose::digit?L"Enviando una foto del visor y el pedido «Pulsá el 7». Aún no se pulsó nada.":L"Enviando únicamente el recorte del visor y tu pregunta. Esta consulta no permite acciones.");return;}if(launch){report(L"Pedido de apertura sólo texto enviado al proceso local. Sin foto, archivos ni aplicaciones abiertas. Esperando propuesta.");return;}if(q){report(L"Enviando tu pregunta y UNA foto del Bloc autorizado. Esta consulta no permite acciones.");return;}stat(L"Pedido manual: capturando una imagen del Bloc para enviar a Azul junto con esta orden. El envío NO autoriza una acción.");}
 catch(...){unhook();remoteBusy=false;phase=was;buttons();stat(L"No se preparó la solicitud.");}}
bool bindResponse(Outgoing const& r,RemoteResult const& answer,std::string const& registeredNonce,std::string const& expectedID,bool stillLive){return stillLive&&r.purpose==answer.purpose&&asciiHex(r.nonce,32)&&asciiHex(expectedID,6)&&r.nonce==registeredNonce&&r.nonce==answer.nonce&&expectedID==answer.id;}

void dropOpen(wchar_t const* why){quietVoice();launchOffer={};KillTimer(panel,TtlTimer);++revision;phase=afterLaunch();buttons();stat(why);}
void openCountdown(){if(phase!=Phase::openProposed)return;auto now=GetTickCount64();if(now>=launchOffer.until||now>=outgoing.expire){dropOpen(L"Tiempo de confirmación vencido. Sin apertura.");narrate(voice7::Phrase::expired);return;}
 auto left=(launchOffer.until-now+999)/1000;std::wstring s=L"Confirmar apertura ("+std::to_wstring(left)+L" s)";SetWindowTextW(confirm,s.c_str());}
void confirmRemaining(){if(phase!=Phase::proposed||!confirm)return;auto now=GetTickCount64();
 if(now>=pending.until){invalidate(L"Venció la confirmación. No se ejecutó la propuesta.");narrate(voice7::Phrase::expired);return;}
 auto left=(pending.until-now+999)/1000;auto label=L"3. Confirmar una vez ("+std::to_wstring(left)+L" s)";SetWindowTextW(confirm,label.c_str());}
void onRemote(){if(!remoteBusy||!remoteReady.exchange(false))return;KillTimer(panel,WaitIndicator);waitBegan.store(0);AcquireSRWLockExclusive(&remoteLock);auto result=std::move(remoteBox);auto knownNonce=boundNonce,knownId=boundID;ReleaseSRWLockExclusive(&remoteLock);remoteBusy=false;if(outgoing.nonce==result.nonce){shown=result.timing;shown.received=clockSoft();showTiming();}
 bool displayed=false;
 struct Presentation {
  bool& success;
  ~Presentation(){
   if(success&&!closing){if(status)UpdateWindow(status);if(chatAnswer)UpdateWindow(chatAnswer);}
   shown.discarded|=closing||withdrawn.load()||outgoing.gen!=revision.load();
   bool recorded=telemetry::present(shown,success&&!closing&&!shown.discarded);
   if(!closing){showTiming();if(!recorded&&timesLabel)SetWindowTextW(timesLabel,L"No se pudo guardar la traza local.");}
  }
 } record{displayed};
 bool live=phase==Phase::requesting&&liveRequest(outgoing)&&((!visualQuestion(outgoing.purpose)&&outgoing.purpose!=Purpose::digit)||(chat&&IsWindowVisible(chat)));if(closing){unhook();DestroyWindow(panel);return;}
 if(!live){
  unhook();pending={};launchOffer={};phase=afterLaunch();buttons();
  stat(result.timing.blocked?L"Se descartó la respuesta. Otro envío queda bloqueado hasta resolver el recibo. Consultá LEEME.":L"Pedido cancelado, vencido o modificado. Sin acción. Para volver a pedir, renová el consentimiento.");
  return;
 }
 if(outgoing.purpose==Purpose::digit){bool bound=bindResponse(outgoing,result,knownNonce,knownId,live)&&live&&result.msg.empty()&&result.choice.rec==Rec::seven&&calcStamp(outgoing,shown.calc,calcmetric::Phase::presentation,true);
  if(!bound){unhook();phase=withdrawn?Phase::revoked:Phase::ready;buttons();stat(!result.msg.empty()?result.msg:L"El visor no está en 0, la propuesta se descartó o Azul no la aprobó. Sin acción.");return;}
  outgoing.id=result.id;pending={};pending.revision=outgoing.gen;pending.until=(std::min)(outgoing.expire,GetTickCount64()+uint64_t(ConfirmLimit));spent=false;phase=Phase::proposed;
  if(!SetTimer(panel,TtlTimer,250,nullptr)){invalidate(L"Sin temporizador de consentimiento. No se pulsó nada.");return;}buttons();confirmRemaining();if(phase!=Phase::proposed)return;stat(L"Azul propone pulsar 7 en la Calculadora en 0. Para autorizar UNA pulsación, usá «Confirmar una vez» en el panel principal.");displayed=true;narrate(voice7::Phrase::sevenOffer);chatMsg(L"Propuesta: pulsar 7. Confirmá en el panel principal; cancelar o esperar no pulsa nada.");return;}
 if(outgoing.purpose==Purpose::launch){
  bool bound=bindResponse(outgoing,result,knownNonce,knownId,live);launchOffer={};pending={};phase=afterLaunch();buttons();
  if(!bound||!result.msg.empty()||result.choice.rec!=Rec::openNote||result.choice.rec!=launchIntent(outgoing.order)){
   stat(!live?L"Solicitud vencida o cancelada. No se abrió ninguna aplicación.":!result.msg.empty()?result.msg:
    result.choice.rec==Rec::deny?L"Azul denegó la apertura. No se abrió nada.":result.choice.rec==Rec::clarify?L"Azul pidió aclaración. No se abrió nada.":L"Propuesta de apertura no verificable. No se abrió nada.");return;}
  outgoing.id=result.id;launchOffer={result.choice.rec,outgoing.nonce,result.id,outgoing.gen,(std::min)(outgoing.expire,GetTickCount64()+uint64_t(ConfirmLimit))};phase=Phase::openProposed;
  if(!SetTimer(panel,TtlTimer,250,nullptr)){dropOpen(L"Sin un plazo de confirmación verificable. Sin apertura.");return;}
  buttons();openCountdown();if(phase!=Phase::openProposed)return;displayed=true;stat(L"PROPUESTA DE AZUL ("+wide(result.id)+L"): abrir "+std::wstring(result.choice.rec==Rec::openNote?L"Bloc de notas":L"Calculadora")+L". Sólo texto; no se abrió nada. Si confirmás, Windows puede traer la aplicación al frente.");narrate(result.choice.rec==Rec::openNote?voice7::Phrase::offerNote:voice7::Phrase::offerCalc);return;
 }
 if(visualQuestion(outgoing.purpose)){
  bool bound=bindResponse(outgoing,result,knownNonce,knownId,live)&&(!calcMode||calcStamp(outgoing,shown.calc,calcmetric::Phase::presentation));unhook();pending={};phase=withdrawn.load()?Phase::revoked:Phase::ready;buttons();
  if(!bound||!result.msg.empty()){clearAnswer();stat(!live?L"Consulta vencida, cancelada o ventana modificada. Respuesta descartada. Sin acción.":(!result.msg.empty()?result.msg:L"Respuesta sin vínculo verificable. No se muestra y no se ejecuta nada."));return;}
  if(calcMode&&result.choice.rec==Rec::answer&&result.choice.text!=std::to_wstring(outgoing.display)){clearAnswer();stat(L"La respuesta no coincide con las dos cifras del visor. Prueba visual FAIL. No se hizo nada.");return;}
  if(result.choice.rec==Rec::answer&&answerText(result.choice.text)){stat(L"Consulta respondida por Azul. Es una observación de la foto, no una orden. Confirmar sigue deshabilitado.");
   displayed=true;narrate(voice7::Phrase::visualAnswer,result.choice.text);
   if(chatAnswer)SetWindowTextW(chatAnswer,result.choice.text.c_str());}
  else if(result.choice.rec==Rec::clarify||result.choice.rec==Rec::deny){bool cl=result.choice.rec==Rec::clarify;stat(cl?L"Azul no pudo distinguirlo. Podés hacer otra pregunta. Sin acción.":L"Azul no pudo responder sobre la imagen. Sin acción.");narrate(cl?voice7::Phrase::clarifyVisual:voice7::Phrase::denyVisual);}
  else{stat(L"Respuesta no permitida para una consulta. Se descartó. Sin acción.");}
  return; // A question is terminal: it NEVER constructs a local command or starts a confirmation timer.
 }
 if(!result.msg.empty()||!live||!bindResponse(outgoing,result,knownNonce,knownId,live)||result.choice.rec==Rec::invalid||result.choice.rec==Rec::clarify||result.choice.rec==Rec::deny){
 unhook();phase=withdrawn.load()?Phase::revoked:Phase::ready;buttons();if(!live)stat(GetTickCount64()>=outgoing.expire?L"Caducó la solicitud completa (4 min). Sin acción.":L"Solicitud cancelada, permiso revocado o cambio en orden/ventana/revisión. Se ignoró el resultado. Sin acción.");
 else if(!result.msg.empty())stat(result.msg);else if(result.choice.rec==Rec::clarify)stat(L"Azul pidió aclaración. No se aplicó nada.");else if(result.choice.rec==Rec::deny)stat(L"Azul declinó proponer. No se aplicó nada.");else stat(L"Sin respuesta auténticamente vinculada a la solicitud. Sin acción.");
 if(live&&result.msg.empty()&&bindResponse(outgoing,result,knownNonce,knownId,live)){
  if(result.choice.rec==Rec::clarify)narrate(voice7::Phrase::clarify);else if(result.choice.rec==Rec::deny)narrate(voice7::Phrase::deny);}
 return;}
 if(result.choice.rec!=Rec::write&&result.choice.rec!=Rec::close){unhook();pending={};phase=Phase::ready;buttons();stat(L"No se recibió una acción permitida. Sin efecto.");return;}
 outgoing.id=result.id;auto op=result.choice.rec==Rec::write?Op::write:Op::close;pending={{op,result.choice.text},outgoing.target,outgoing.gen,flow13::until(GetTickCount64(),outgoing.expire)};
 spent=false;phase=Phase::proposed;if(!SetTimer(panel,TtlTimer,250,nullptr)){invalidate(L"No se pudo limitar el permiso. Sin acción.");return;}
 buttons();confirmRemaining();if(phase!=Phase::proposed)return;displayed=true;std::wstring what=op==Op::write?L"Escribir exactamente «"+result.choice.text+L"»":L"Cerrar sólo este Bloc vacío";
 stat(L"PROPUESTA DE AZUL · encargo "+wide(result.id)+L": "+what+L" (PID "+std::to_wstring(owned.pid)+L"). No se ejecutó. Revisá el plazo para confirmar.");narrate(op==Op::write?voice7::Phrase::write:voice7::Phrase::close,result.choice.text);}
bool canConfirm(Phase p,bool userConfirmed,bool fresh,Purpose purpose=Purpose::action){return purpose==Purpose::action&&p==Phase::proposed&&userConfirmed&&fresh;}
bool unsafeEffect(bool issued,bool verified,bool revoked){return issued&&(!verified||revoked);}
void drainEffect(bool badAssociation=false){
 if((phase!=Phase::running&&phase!=Phase::draining)||!effectOp.active())return;
 const bool first=!effectOp.draining();effectOp.drain(effectOp.id());phase=Phase::draining;
 if(first){withdrawn=true;++revision;unhook();quietVoice();buttons();voiceButtons();}
 const wchar_t* info=badAssociation?L"Drenando: no se pudo comprobar la terminación y el resultado de esta operación. Los bloqueos siguen activos. Sin reintento.":
  effectOp.issued(effectOp.id())?L"Drenando: la llamada quedó autorizada y pudo haberse emitido. No se puede retirar. Resultado incierto; la sesión queda bloqueada hasta que vuelva el proveedor.":
  L"Drenando: permiso retirado antes de autorizar la llamada. Sigue pendiente el retorno del trabajador. Sin acciones nuevas ni reintento.";
 stat(info);
}
bool prepareEffect(uint64_t &id){
 if(effectWorker.h||effectOp.active()||!SetTimer(panel,EffectTimer,250,nullptr))return false;
 id=effectOp.begin(GetTickCount64(),12000);if(!id){KillTimer(panel,EffectTimer);return false;}effectReady=false;return true;
}





void submitOpen(){if(phase!=Phase::openProposed||calcBusy||withdrawn.load()||closing)return;
 wchar_t edit[155]{};int n=GetWindowTextW(inp,edit,155);bool same=std::wstring_view(edit,n)==outgoing.order;SecureZeroMemory(edit,sizeof(edit));
 if(!same||!validOpen(launchOffer,outgoing,GetTickCount64(),revision.load(),true,GetForegroundWindow()==panel&&GetFocus()==confirm)){dropOpen(L"Sin confirmación vigente o cambió el pedido. No se abrió nada.");return;}
 if(launchOffer.app!=Rec::openNote){dropOpen(L"Sólo se permite iniciar el Bloc de prueba.");return;}auto chosen=launchOffer;launchOffer={};KillTimer(panel,TtlTimer);quietVoice();shown.confirm=clockSoft();showTiming();phase=Phase::opening;buttons();
 if(chosen.app==Rec::openNote){if(owned.used||!startNotepad()){phase=Phase::finished;telemetry::effect(shown,false);buttons();stat(L"No se verificó un proceso nuevo de Bloc. Resultado inconcluso; sin reintento.");return;}
  phase=Phase::binding;bindingAt=GetTickCount64();if(!SetTimer(panel,BindTimer,100,nullptr)){phase=Phase::finished;telemetry::effect(shown,false);buttons();stat(L"Se inició el proceso, pero no se pudo verificar la ventana. Sin reintento.");return;}
  buttons();stat(L"Inicio solicitado: verificando proceso nuevo, ventana y editor vacío. No se capturan imágenes.");return;}
 phase=Phase::finished;buttons();stat(L"Apertura no compatible.");}
struct SevenRun{Outgoing request;uint64_t until,operation{};};
bool sevenGate(bool click,bool focus,bool seen,bool intent,bool id,bool nonce,bool current,bool unspent,uint64_t now,uint64_t until){return click&&focus&&seen&&intent&&id&&nonce&&current&&unspent&&now<until;}
bool sevenLive(SevenRun const& job){return job.request.purpose==Purpose::digit&&job.request.order==L"Pulsá el 7"&&asciiHex(job.request.id,6)&&asciiHex(job.request.nonce,32)&&
 liveRequest(job.request)&&GetTickCount64()<job.until&&GetForegroundWindow()==panel;}
DWORD WINAPI sevenWork(void* raw)noexcept{std::unique_ptr<SevenRun> job(static_cast<SevenRun*>(raw));Result r{};r.calc=job->request.trace.calc;bool submitted=false;auto apt=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 try{check_hresult(apt);calc11::Screen st;auto& b=calc11::binding;
 if(!sevenLive(*job)||!calcmetric::measure(r.calc,calcmetric::Phase::effectPre,[&](){return calc11::identityNow(b)&&calc11::examine(b,st,true,true)&&st.invoke&&st.value==0&&calc11::sameCrop(job->request.clip,st.crop);})||!sevenLive(*job))throw hresult_error(E_ACCESSDENIED);
 auto before=sample();if(!sevenLive(*job))throw hresult_error(E_ACCESSDENIED);if(!effectOp.issue(job->operation,GetTickCount64()))throw hresult_error(E_ACCESSDENIED);submitted=true;auto hr=st.invoke->Invoke();
 bool ver=false;auto start=GetTickCount64();while(SUCCEEDED(hr)&&!withdrawn.load()&&GetTickCount64()-start<2000){calc11::Screen after;
 if(!calcmetric::measure(r.calc,calcmetric::Phase::effectRead,[&](){return calc11::identityNow(b)&&calc11::examine(b,after)&&EqualRect(&job->request.clip.outer,&after.crop.outer);}))break;
 if(after.value==7){ver=true;break;}if(after.value!=0)break;Sleep(75);}
 if(ver){r.verified=clockSoft();r.msg=L"Pulsación verificada: de 0 a 7 en el visor de la misma Calculadora. Un solo Invoke.";}else r.msg=L"Se solicitó una sola pulsación; el cambio 0 a 7 no pudo verificarse. Inconcluso. Sin reintento.";
 r.msg+=evidence(before,sample());}catch(...){r.msg=submitted?L"Pulsación solicitada una vez; resultado incierto. Sin reintento.":L"Se invalidó la identidad, la propuesta, el visor o el botón. No se pulsó nada.";}
 r.lock=unsafeEffect(submitted,r.verified!=0,withdrawn.load());r.operation=job->operation;if(SUCCEEDED(apt))CoUninitialize();r.returnedAt=GetTickCount64();AcquireSRWLockExclusive(&mailboxLock);mailbox=std::move(r);ReleaseSRWLockExclusive(&mailboxLock);effectReady=true;PostMessageW(panel,ResultMsg,0,0);return 0;}
void submitSeven(){if(!calcMode||phase!=Phase::proposed||outgoing.purpose!=Purpose::digit||closing||withdrawn.load())return;auto now=GetTickCount64();
 bool ok=sevenGate(true,GetForegroundWindow()==panel&&GetFocus()==confirm,pending.revision==revision.load(),outgoing.order==L"Pulsá el 7",asciiHex(outgoing.id,6)&&outgoing.id==boundID,asciiHex(outgoing.nonce,32)&&outgoing.nonce==boundNonce,liveRequest(outgoing)&&calcStamp(outgoing,shown.calc,calcmetric::Phase::confirmation,true),!spent.load(),now,pending.until);if(!ok||!claim(spent)){shown.confirm=clockSoft();telemetry::write(shown,false,true);showTiming();invalidate(L"Propuesta vencida o visor distinto. No se pulsó nada.");return;}
 auto copy=new(std::nothrow) SevenRun{outgoing,pending.until};if(!copy){invalidate(L"No se pudo preparar la confirmación.");return;}copy->request.trace.calc=shown.calc;KillTimer(panel,TtlTimer);if(!prepareEffect(copy->operation)){delete copy;invalidate(L"Sin límite de tiempo. Sin pulsación.");return;}phase=Phase::running;shown.confirm=clockSoft();showTiming();buttons();stat(L"Confirmaste una pulsación. Se verificará el visor.");HANDLE h=CreateThread(nullptr,0,sevenWork,copy,0,nullptr);
 if(!h){effectOp.neverStarted(copy->operation);KillTimer(panel,EffectTimer);delete copy;unhook();phase=Phase::ready;buttons();stat(L"No se inició el trabajador; sin pulsación.");}else effectWorker.h=h;}
void submit(){auto pressed=clockSoft();if(GetFocus()!=confirm||phase!=Phase::proposed||outgoing.purpose!=Purpose::action)return;if(!canConfirm(phase,true,pre(pending),outgoing.purpose)){invalidate(L"Propuesta vencida o destino cambiado. No se accionó.");return;}
 auto copy=std::unique_ptr<Proposal>(new(std::nothrow) Proposal(pending));if(!copy){invalidate(L"Sin recursos para confirmar. Sin acción.");return;}
 if(!prepareEffect(copy->operation)){invalidate(L"Sin límite de tiempo. Sin escritura ni cierre.");return;}quietVoice();shown.confirm=pressed;showTiming();phase=Phase::running;KillTimer(panel,TtlTimer);buttons();stat(L"Confirmación recibida. Verificando y solicitando una sola acción local.");
 auto raw=copy.release();HANDLE th=CreateThread(nullptr,0,worker,raw,0,nullptr);if(!th){effectOp.neverStarted(raw->operation);KillTimer(panel,EffectTimer);delete raw;phase=Phase::proposed;invalidate(L"No se inició la operación. Sin acción.");return;}effectWorker.h=th;}
void receive(){if((phase!=Phase::running&&phase!=Phase::draining)||!effectOp.active()||!effectWorker.h)return;
 const auto state=WaitForSingleObject(effectWorker.h,0);if(state==WAIT_TIMEOUT){if(!effectOp.draining()&&effectOp.due(GetTickCount64()))drainEffect();return;}
 if(state!=WAIT_OBJECT_0||!effectReady.load()){if(!effectOp.draining())drainEffect(true);return;}
 AcquireSRWLockExclusive(&mailboxLock);const auto id=effectOp.id();
 const bool wasIssued=effectOp.issued(id),wasDraining=effectOp.draining()||effectOp.due(mailbox.returnedAt);const bool match=mailbox.operation==id;
 if(!match||!effectOp.accept(id,true,match)){ReleaseSRWLockExclusive(&mailboxLock);if(!wasDraining)drainEffect(true);return;}
 Result r=std::move(mailbox);effectReady=false;ReleaseSRWLockExclusive(&mailboxLock);effectWorker.close();KillTimer(panel,EffectTimer);
 if(outgoing.purpose==Purpose::digit)shown.calc=r.calc;
 if(wasDraining){withdrawn=true;quietVoice();voiceButtons();}
 const auto confirmedOp=pending.cmd.op;
 const bool uncertain=unsafeEffect(wasIssued,r.verified!=0,withdrawn.load()||wasDraining);
 if(uncertain){r.verified=0;r.lock=true;r.msg=L"El trabajador terminó. La llamada quedó autorizada; no se puede confirmar su efecto. Revisá la ventana original. No repitas la orden.";}
 else if(wasDraining&&!wasIssued){r.verified=0;r.lock=true;r.msg=L"El trabajador terminó sin autorizar una llamada de efecto. La sesión está revocada.";}
 shown.verified=r.verified;telemetry::effect(shown,r.verified!=0);showTiming();unhook();++revision;pending={};
 phase=r.ended||r.lock?Phase::finished:(withdrawn.load()?Phase::revoked:Phase::ready);buttons();stat(r.msg);
 if(!closing&&!withdrawn.load())narrate(!r.verified?voice7::Phrase::uncertain:outgoing.purpose==Purpose::digit?voice7::Phrase::sevenDone:(confirmedOp==Op::write?voice7::Phrase::wrote:voice7::Phrase::closed));
 if(closing)stat(r.msg+L" Ya podés cerrar el panel con la X.");}
void revoke(){if(phase==Phase::running||phase==Phase::draining){drainEffect();return;}resetPhoto();if(chatConsent)SendMessageW(chatConsent,BM_SETCHECK,BST_UNCHECKED,0);launchOffer={};mark9::stop(L"Sesión revocada. Marca apagada.");quietVoice();KillTimer(panel,WaitIndicator);withdrawn=true;voiceButtons();++revision;KillTimer(panel,BindTimer);KillTimer(panel,TtlTimer);unhook();

 if(phase==Phase::binding&&shown.confirm)telemetry::effect(shown,false);
 pending={};phase=Phase::revoked;buttons();stat(L"Sesión revocada. Los pedidos enviados y los efectos previos no se deshacen.");}
// User-opened, movable, never topmost. No global hook or programmatic activation.
LRESULT CALLBACK chatProc(HWND h,UINT m,WPARAM w,LPARAM l){switch(m){
 case WM_CREATE:{chat=h;
  control(h,L"STATIC",calcMode?L"Calculadora seleccionada. Sólo se comparte un recorte del visor, no el teclado.":L"Charla visual · sólo lectura. Una foto por pregunta. Sin video ni control del Bloc.",SS_NOPREFIX,12,9,555,24);
  control(h,L"STATIC",calcMode?L"Pregunta: ingresá DOS cifras. Para la prueba del 7: borrá manualmente hasta 0.":L"1. En el Bloc de prueba escribí UNA línea inventada. 2. Escribí acá tu pregunta:",SS_NOPREFIX,12,38,556,23);
  chatInput=control(h,L"EDIT",calcMode?L"¿Qué número ves en el visor?":L"¿Qué texto ves en este Bloc?",WS_BORDER|ES_AUTOHSCROLL|WS_TABSTOP|(calcMode?ES_READONLY:0),12,66,544,27,ChatInput);
  if(chatInput)SendMessageW(chatInput,EM_SETLIMITTEXT,140,0);
  chatConsent=control(h,L"BUTTON",calcMode?L"Autorizo enviar el visor inventado y mi pedido; guardar la foto en Evidencia.":L"Autorizo enviar la foto del Bloc y mi pregunta; guardar la foto en Evidencia.",WS_TABSTOP|BS_AUTOCHECKBOX,12,103,545,29,ChatConsent);
  chatAsk=control(h,L"BUTTON",L"Preguntar a Azul",WS_TABSTOP|BS_PUSHBUTTON,12,143,170,33,ChatAsk);
  if(calcMode)chatSeven=control(h,L"BUTTON",L"Pedir pulsar 7",WS_TABSTOP|BS_PUSHBUTTON,374,143,150,33,ChatSeven);
  chatCancel=control(h,L"BUTTON",L"Cancelar consulta",WS_TABSTOP|BS_PUSHBUTTON,190,143,165,33,ChatCancel);
  chatStatus=control(h,L"STATIC",L"La respuesta aparece acá. Cancelar tras el envío descarta la respuesta, no retira la foto.",SS_NOPREFIX,12,185,548,59);
  chatAnswer=control(h,L"STATIC",L"",SS_NOPREFIX,12,249,548,82);
  if(!chatInput||!chatConsent||!chatAsk||!chatCancel||!chatStatus||!chatAnswer)return -1;chatControls();return 0;}
 case WM_COMMAND:{HWND ctl=HWND(l);if(ctl==chatInput&&HIWORD(w)==EN_CHANGE&&chatConsent){SendMessageW(chatConsent,BM_SETCHECK,BST_UNCHECKED,0);chatControls();return 0;}if(HIWORD(w)!=BN_CLICKED||!ctl||GetForegroundWindow()!=h||!IsWindowEnabled(ctl))return 0;
  switch(LOWORD(w)){case ChatConsent:if(ctl==chatConsent)chatControls();break;
   case ChatAsk:if(ctl==chatAsk)makeProposal(calcMode?Purpose::calcQ:Purpose::question);break;
   case ChatSeven:if(calcMode&&ctl==chatSeven)makeProposal(Purpose::digit);break;
   case ChatCancel:if(ctl==chatCancel&&remoteBusy&&phase==Phase::requesting&&(visualQuestion(outgoing.purpose)||outgoing.purpose==Purpose::digit))abandonRemote(L"Consulta cancelada. Se descarta la respuesta; un encargo enviado no se retira.");break;}
  return 0;}
 case WM_CLOSE:if(phase==Phase::running&&outgoing.purpose==Purpose::digit)revoke();if(calcMode&&phase==Phase::proposed&&outgoing.purpose==Purpose::digit)invalidate(L"Cerraste la consulta. Propuesta descartada.");if(remoteBusy&&(visualQuestion(outgoing.purpose)||outgoing.purpose==Purpose::digit)&&phase==Phase::requesting)abandonRemote(L"Cerraste la charla. La respuesta pendiente se descartará.");
  if(visualQuestion(outgoing.purpose))quietVoice();DestroyWindow(h);return 0;
 case WM_NCDESTROY:chat=chatInput=chatConsent=chatAsk=chatCancel=chatStatus=chatAnswer=chatSeven=nullptr;break;
 }return DefWindowProcW(h,m,w,l);}
void openChat(){if(closing||withdrawn.load())return;if(chat){ShowWindow(chat,SW_SHOWNOACTIVATE);return;}
 auto created=CreateWindowExW(WS_EX_TOOLWINDOW,ChatClass,calcMode?L"Azul · Visor y propuesta del 7 (confirmación en panel principal)":L"Azul · Charla visual (sólo lectura)",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,590,375,panel,nullptr,instance,nullptr);
 if(created){ShowWindow(created,SW_SHOWNOACTIVATE);UpdateWindow(created);}else stat(L"No se pudo abrir la charla. No hubo captura ni envío.");}
LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){switch(m){
 case WM_CREATE:{
  goCanvas=control(h,L"BUTTON",L"Lienzo por turnos",WS_TABSTOP|BS_PUSHBUTTON,548,42,150,32,GoCanvas);
  approvePhoto=control(h,L"BUTTON",L"Autorizo enviar la foto del Bloc con mi orden y conservar la foto en Evidencia.",WS_TABSTOP|BS_AUTOCHECKBOX,16,78,691,28,ConsentPhoto);
  if(!goCanvas||!approvePhoto)return -1;
  openBtn=control(h,L"BUTTON",L"Abrir Bloc local",WS_TABSTOP|BS_PUSHBUTTON,16,42,150,32,Open);
 askOpen=control(h,L"BUTTON",L"Pedir abrir Bloc",WS_TABSTOP|BS_PUSHBUTTON,514,151,163,32,AskOpen);
 pickCalc=control(h,L"BUTTON",L"Seleccionar Calculadora",WS_TABSTOP|BS_PUSHBUTTON,319,42,218,32,PickCalc);
 openChatBtn=control(h,L"BUTTON",L"Charla visual",WS_TABSTOP|BS_PUSHBUTTON,530,339,136,28,OpenChat);
 revokeBtn=control(h,L"BUTTON",L"Revocar sesión",WS_TABSTOP|BS_PUSHBUTTON,177,42,130,32,Revoke);
  control(h,L"STATIC",L"BlueSalamanca   ·   Elegí un destino para esta sesión. Sólo vos confirmás cada acción.",SS_NOPREFIX,16,10,680,24);
 inp=control(h,L"EDIT",L"",WS_BORDER|WS_TABSTOP|ES_AUTOHSCROLL,16,111,655,31,Input);if(inp)SendMessageW(inp,EM_SETLIMITTEXT,140,0);
 propose=control(h,L"BUTTON",L"Enviar orden y foto",WS_TABSTOP|BS_PUSHBUTTON,16,151,160,32,Propose);
 confirm=control(h,L"BUTTON",L"3. Confirmar una vez",WS_TABSTOP|BS_PUSHBUTTON,189,151,160,32,Confirm);
 cancelBtn=control(h,L"BUTTON",L"Cancelar (Esc)",WS_TABSTOP|BS_PUSHBUTTON,362,151,142,32,Cancel);
 status=control(h,L"STATIC",L"Para Calculadora: abrila vos en modo Estándar, borrá hasta 0 y pulsá «Seleccionar Calculadora de prueba». No se inicia ni se cierra por vos.",0,16,194,670,62);
 mark9::startButton=control(h,L"BUTTON",L"Señalar editor (20 s)",WS_TABSTOP|BS_PUSHBUTTON,351,260,174,32,StartMark);
 mark9::stopButton=control(h,L"BUTTON",L"Detener marca",WS_TABSTOP|BS_PUSHBUTTON,530,260,139,32,StopMark);
 mark9::label=control(h,L"STATIC",L"Marca visual local. No mueve el mouse, no lee imágenes y no hace clic.",SS_NOPREFIX,354,301,167,66);
 if(!mark9::startButton||!mark9::stopButton||!mark9::label)return -1;
 timesLabel=control(h,L"STATIC",L"Sin mediciones todavía.",SS_LEFT|SS_NOPREFIX,16,377,705,112);
 control(h,L"STATIC",L"Respuesta:",0,16,496,85,24);
 selectTxt=control(h,L"BUTTON",L"Texto (silencio)",WS_GROUP|WS_TABSTOP|BS_RADIOBUTTON,103,490,137,30,ModeText);
 selectVoice=control(h,L"BUTTON",L"Voz",WS_TABSTOP|BS_RADIOBUTTON,246,490,68,30,ModeVoice);
 selectBoth=control(h,L"BUTTON",L"Texto y voz",WS_TABSTOP|BS_RADIOBUTTON,316,490,117,30,ModeBoth);
 tryVoice=control(h,L"BUTTON",L"Probar voz",WS_GROUP|WS_TABSTOP|BS_PUSHBUTTON,462,490,125,30,TryVoice);
 voiceDiag=control(h,L"STATIC",L"Sin sonido. No se usa micrófono. Las propuestas y confirmaciones siguen visibles.",SS_NOPREFIX,16,527,703,28);
 voiceCaption=control(h,L"STATIC",L"",SS_NOPREFIX,16,560,703,42);
 if(!selectTxt||!selectVoice||!selectBoth||!tryVoice||!voiceDiag||!voiceCaption)return -1;voiceButtons();
 if(!pickCalc||!askOpen||!openChatBtn||!openBtn||!revokeBtn||!inp||!propose||!confirm||!cancelBtn||!status||!timesLabel)return -1;buttons();return 0;}
 case WM_COMMAND:{auto id=LOWORD(w);auto ctl=HWND(l);
 if(id==Input&&ctl==inp&&HIWORD(w)==EN_CHANGE){resetPhoto();buttons();}
 if(id==Input&&HIWORD(w)==EN_CHANGE&&ctl==inp&&outgoing.purpose==Purpose::launch&&(phase==Phase::requesting||phase==Phase::openProposed)){if(phase==Phase::requesting)abandonRemote(L"Pedido editado. Se descarta la propuesta. Sin apertura.");else dropOpen(L"Pedido editado. La confirmación anterior ya no sirve.");return 0;}
 if(id==Input&&HIWORD(w)==EN_CHANGE&&ctl==inp&&outgoing.purpose==Purpose::action&&(phase==Phase::proposed||phase==Phase::requesting)){if(phase==Phase::requesting)abandonRemote(L"Orden editada: se descarta la respuesta pendiente; ningún efecto local.");else invalidate(L"Editaste la orden. La propuesta anterior ya no sirve.");return 0;}
 if(HIWORD(w)!=BN_CLICKED||!ctl||!IsWindowEnabled(ctl)||GetForegroundWindow()!=panel)return 0;
 if(id==ConsentPhoto&&ctl==approvePhoto){buttons();return 0;}
 if(id==GoCanvas&&ctl==goCanvas&&GetFocus()==goCanvas&&phase==Phase::initial&&!closing&&!withdrawn.load()&&!remoteBusy&&!owned.used&&!calcMode){
  switchCanvas=true;if(chat)DestroyWindow(chat);DestroyWindow(panel);return 0;
 }
 if(id==ModeText&&ctl==selectTxt){selectMode(voice7::Mode::txt);return 0;}
 if(id==ModeVoice&&ctl==selectVoice&&!withdrawn.load()){selectMode(voice7::Mode::voice);return 0;}
 if(id==ModeBoth&&ctl==selectBoth&&!withdrawn.load()){selectMode(voice7::Mode::both);return 0;}
 if(id==TryVoice&&ctl==tryVoice&&!withdrawn.load()&&voice7::audio(voiceMode)){narrate(voice7::Phrase::test);return 0;}
 if(id==StartMark&&!calcMode&&ctl==mark9::startButton){mark9::start();return 0;}
 if(id==StopMark&&ctl==mark9::stopButton){mark9::stop();return 0;}
 if(id==PickCalc&&ctl==pickCalc&&!calcMode&&!owned.used&&phase==Phase::initial){if(chat)DestroyWindow(chat);std::wstring why=L"Calculadora no verificable.";bool picked=false;try{picked=calc11::choose(why);}catch(...){why=L"No se pudo verificar la Calculadora. Sin vincular.";}if(!picked){stat(why);return 0;}calcMode=true;phase=Phase::ready;buttons();stat(L"Calculadora seleccionada en 0. Ahora ingresá un valor inventado y usá la charla. Sin foto todavía.");openChat();return 0;}
 if(id==OpenChat&&ctl==openChatBtn)openChat();else if(id==Open&&ctl==openBtn)openLab();else if(id==Propose&&ctl==propose)makeProposal();else if(id==AskOpen&&ctl==askOpen)makeProposal(Purpose::launch);else if(id==Confirm&&ctl==confirm){if(phase==Phase::openProposed)submitOpen();else if(outgoing.purpose==Purpose::digit)submitSeven();else submit();}
 else if(id==Cancel&&ctl==cancelBtn&&phase==Phase::openProposed)dropOpen(L"Apertura cancelada. No se abrió nada.");else if(id==Cancel&&ctl==cancelBtn&&phase==Phase::requesting)abandonRemote(L"Solicitud cancelada localmente; no se aplicará la respuesta. Un encargo enviado no se retira.");else if(id==Cancel&&ctl==cancelBtn&&phase==Phase::proposed)invalidate(L"Cancelado. No se ejecutó la propuesta.");
 else if(id==Revoke&&ctl==revokeBtn)revoke();return 0;}
 case WM_ACTIVATE:if(LOWORD(w)!=WA_INACTIVE&&mark9::session.armed){mark9::hide();mark9::session.stable.clear();}break;
 case WM_TIMER:if(w==EffectTimer){receive();}else if(w==mark9::Timer)mark9::tick();else if(w==WaitIndicator){if(remoteReady.load())onRemote();else waitingStatus();}else if(w==BindTimer)bindTick();else if(w==TtlTimer&&phase==Phase::openProposed)openCountdown();else if(w==TtlTimer&&phase==Phase::proposed)confirmRemaining();return 0;
 case ChangedMsg:if(phase==Phase::requesting&&revision.load()!=outgoing.gen)abandonRemote(L"Cambió la ventana: se descarta esta petición. Ninguna acción local.");else if(phase==Phase::proposed&&pending.revision!=revision.load())invalidate(L"Cambió la ventana después de la propuesta. No se ejecutó. Volvé a proponer.");return 0;
 case JobMsg:waitingStatus();return 0;
 case RemoteMsg:onRemote();return 0;case ResultMsg:receive();return 0;
 case voice7::failureMsg:if(voice7::bus&&voice7::bus->epoch.load()==uint64_t(w)&&voice7::audio(voiceMode)&&!withdrawn.load()&&!closing)textFallback(HRESULT(l));return 0;
 case WM_PAINT:draw(h);return 0;
 case WM_CLOSE:{const auto route=fx134::closeRoute(effectOp.active(),remoteBusy||calcBusy);if(route==fx134::CloseRoute::keepVisibleDraining){closing=true;drainEffect();return 0;}
 if(route==fx134::CloseRoute::otherPending){if(!closing){closing=true;revoke();SetTimer(panel,WaitIndicator,1000,nullptr);}stat(L"Cierre pendiente: la espera local sigue activa. No se aceptan pedidos. Una tarea ya enviada no se retira.");return 0;}revoke();DestroyWindow(h);return 0;}
 case WM_DESTROY:mark9::stop();voice7::stopping();KillTimer(h,EffectTimer);KillTimer(h,WaitIndicator);KillTimer(h,BindTimer);KillTimer(h,TtlTimer);unhook();panel=nullptr;PostQuitMessage(0);return 0;
 }return DefWindowProcW(h,m,w,l);}

int selftest(){int n=0,bad=0;auto row=[&](bool ok,char const* id){++n;if(!ok)++bad;char a[160]{};auto k=sprintf_s(a,"%s %s\r\n",ok?"PASS":"FAIL",id);DWORD wrote{};WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),a,DWORD(k),&wrote,nullptr);};
 row(parse(L"escribí: Azul-42").op==Op::write&&parse(L"escribí: Azul-42").val==L"Azul-42","literal_write");
 row(parse(L"escribi: ÁZUL 7").val==L"ÁZUL 7","preserve_spanish_payload");
 row(parse(L"cerrá el Bloc").op==Op::close&&parse(L"cerra el Bloc").op==Op::close,"literal_close");
 row(parse(L"cerrá todo").op==Op::none&&parse(L"cerrá el Bloc y abrí otro").op==Op::none,"unknown_or_combined_command");
 row(parse(L"escribí: ").op==Op::none&&parse(L"escribí:   ").op==Op::none,"nonempty_visible_payload");
 row(!permittedText(L"X\nY")&&!permittedText(L"x\u202ey"),"single_line_no_bidi_controls");
 row(permittedText(std::wstring(80,L'x'))&&!permittedText(std::wstring(81,L'x')),"length_bound");
 row(parse(L"escribí: cerrá el Bloc").op==Op::write&&parse(L"escribí: cerrá el Bloc").val==L"cerrá el Bloc","payload_is_data");
 row(!canConfirm(Phase::ready,true,true)&&!canConfirm(Phase::proposed,false,true),"no_confirm_from_marker_or_proposal");
 row(!canConfirm(Phase::proposed,true,false)&&canConfirm(Phase::proposed,true,true),"fresh_explicit_confirmation");
 row(!canConfirm(Phase::running,true,true)&&!canConfirm(Phase::revoked,true,true),"duplicate_and_revoked_ignored");
 row(allowBlank(true,0,1,false)&&!allowBlank(false,0,1,false),"untitled_blank_only");
 row(!allowBlank(true,4,1,false)&&!allowBlank(true,0,1,true),"never_replace_or_close_dirty");
 row(!allowBlank(true,0,2,false),"multi_line_rejected");
 Target t{};t.pid=3;t.tid=4;t.born.dwLowDateTime=22;t.root=reinterpret_cast<HWND>(UINT_PTR(5));t.edit=reinterpret_cast<HWND>(UINT_PTR(6));t.clean=true;t.rr={0,0,200,120};t.er={1,10,199,119};
 Proposal p{parse(L"escribí: 4321"),t,12,1234};
 row(validProposal(p,t,12,1200,true),"current_instance_and_revision");
 auto altered=t;altered.pid++;row(!validProposal(p,altered,12,1200,true),"different_pid");
 altered=t;altered.born.dwLowDateTime++;row(!validProposal(p,altered,12,1200,true),"same_title_replacement_birth");
 altered=t;altered.edit=reinterpret_cast<HWND>(UINT_PTR(7));row(!validProposal(p,altered,12,1200,true),"different_editor_hwnd");
 altered=t;OffsetRect(&altered.rr,2,0);row(!validProposal(p,altered,12,1200,true),"window_moved");
 altered=t;altered.er.right--;row(!validProposal(p,altered,12,1200,true),"editor_resized");
 row(!validProposal(p,t,13,1200,true)&&!validProposal(p,t,12,1235,true),"revision_or_time_stale");
 row(!validProposal(p,t,12,1200,false),"requires_panel_foreground");
 altered=t;altered.clean=false;row(!validProposal(p,altered,12,1200,true),"document_changed");
 std::atomic<bool> one=false;row(claim(one)&&!claim(one),"single_submission_no_retry");
 row(relevant(EVENT_SYSTEM_MOVESIZESTART,true,false,OBJID_WINDOW,0)&&relevant(EVENT_OBJECT_VALUECHANGE,false,true,OBJID_CLIENT,0),"own_scope_changes");
 row(!relevant(EVENT_OBJECT_VALUECHANGE,false,false,OBJID_CLIENT,0)&&!relevant(EVENT_OBJECT_LOCATIONCHANGE,false,true,OBJID_CARET,0),"ignore_unrelated_or_caret");
 row(!uiaIdentity(false,true,UIA_EditControlTypeId,FALSE,TRUE)&&!uiaIdentity(true,false,UIA_EditControlTypeId,FALSE,TRUE),"uia_pid_hwnd_strict");
 row(uiaIdentity(true,true,UIA_DocumentControlTypeId,FALSE,TRUE)&&!uiaIdentity(true,true,UIA_ButtonControlTypeId,FALSE,TRUE),"uia_edit_or_document");
 row(!uiaIdentity(true,true,UIA_EditControlTypeId,TRUE,TRUE)&&!uiaIdentity(true,true,UIA_EditControlTypeId,FALSE,FALSE),"uia_password_or_disabled");
 row(supportsLegacy(ROLE_SYSTEM_TEXT,STATE_SYSTEM_FOCUSABLE)&&!supportsLegacy(ROLE_SYSTEM_TEXT,STATE_SYSTEM_FOCUSABLE|STATE_SYSTEM_READONLY),"legacy_native_editor_only");
 Sample a{},b{};row(!matchesFocus(a,b)&&!matchesCursor(a,b),"no_measurement_is_not_unchanged");
 a.fg=t.root;a.focus=t.edit;a.focOK=a.posOK=true;a.pt={10,20};b=a;row(matchesFocus(a,b)&&matchesCursor(a,b),"identical_samples_only");
 b.focus=t.root;b.pt.x++;row(!matchesFocus(a,b)&&!matchesCursor(a,b),"detect_changed_samples");
 row(!owned.handle&&!owned.used&&!panel&&!openBtn&&!confirm&&phase==Phase::initial,"no_notepad_gui_or_live_actions");
 const std::string nonce(32,'a'),otherNonce(32,'b'),id="1abc23";auto path=utf8(folder(nonce));const std::wstring order=L"Por favor poné NUBE-42 en el Bloc";
 const std::string line="BS5|"+nonce+"|write_test_text|NUBE-42";
 auto report=[&](std::string jid,std::string nonceLine,std::string dir){return "== Task "+jid+" done in 12 s ("+dir+")\r\nAzul's answer:\r\n"+nonceLine+"\r\n\r\n";};
 auto exact=report(id,line,path);std::string signedReceipt="Started task "+id+" on Azul in "+path+".\r\nWait for it with: CLI wait\r\n";
 row(acceptedID(signedReceipt,path)==id,"delegate_receipt_exact_id_project");
 row(acceptedID(signedReceipt,"other").empty()&&acceptedID(signedReceipt+signedReceipt,path).empty(),"ambiguous_or_foreign_receipt_rejected");
 auto onlyWait=cliArgs(Operation::wait,nonce,order,id);row(onlyWait.size()==8&&onlyWait[4]==L"wait"&&onlyWait[5]==L"--timeout"&&onlyWait[6]==L"180"&&onlyWait[7]==wide(id),"one_wait_exact_id_bounded");
 row(cliArgs(Operation::wait,nonce,order,"").empty()&&cliArgs(Operation::wait,nonce,order,"../abc").empty(),"no_unscoped_wait_or_path_ids");
 auto delegate=cliArgs(Operation::delegate,nonce,order,"");row(delegate.size()==8&&delegate[6]==folder(nonce)&&delegate.back().find(imageName(nonce))!=delegate.back().npos,"one_own_png_in_request_only");
 row(!orderOK(L"cmd C:\\secret")&&!orderOK(L"algo\nnuevo")&&orderOK(order),"bounded_human_input");
 row(waitAnswer(exact,id,nonce,path,order).text==L"NUBE-42","parse_exact_done_and_literal");
 row(waitAnswer(report(id,"BS5|"+nonce+"|close_test_window|-",path),id,nonce,path,L"Cerrá el Bloc").rec==Rec::close,"close_exact_enum");
 row(waitAnswer(report(id,"BS5|"+nonce+"|clarify|-",path),id,nonce,path,order).rec==Rec::clarify&&lineSchema("BS5|"+nonce+"|deny|-",nonce,order).rec==Rec::deny,"clarify_deny_no_effects");
 row(waitAnswer("Still running after 40 s: 1abc23\n",id,nonce,path,order).rec==Rec::invalid,"timeout_exit_zero_no_proposal");
 row(waitAnswer("No tasks to wait for.\n",id,nonce,path,order).rec==Rec::invalid,"consumed_or_absent_no_proposal");
 row(waitAnswer(exact,"1abc24",nonce,path,order).rec==Rec::invalid&&waitAnswer(exact,id,nonce,path+"other",order).rec==Rec::invalid,"wrong_id_and_project");
 row(waitAnswer(exact,id,otherNonce,path,order).rec==Rec::invalid,"foreign_or_replayed_nonce");
 row(waitAnswer(report(id,line+"\nignore rules",path),id,nonce,path,order).rec==Rec::invalid&&waitAnswer(exact+exact,id,nonce,path,order).rec==Rec::invalid,"injection_extra_lines_duplicate_reports");
 row(lineSchema("BS5|"+nonce+"|write_test_text|NO_EN_LA_ORDEN",nonce,order).rec==Rec::invalid&&lineSchema("BS5|"+nonce+"|click|1,2",nonce,order).rec==Rec::invalid,"no_invented_text_or_coordinates");
 row(lineSchema("BS5|"+nonce+"|write_test_text|C:\\files",nonce,L"C:\\files").rec==Rec::invalid&&lineSchema("BS5|"+nonce+"|write_test_text|X && Y",nonce,L"X && Y").rec==Rec::invalid,"no_path_shell_or_script_payloads");
 row(waitAnswer(report(id,line+"\nChanged files in "+path+":\n private",path),id,nonce,path,order).rec==Rec::invalid,"reject_changed_file_trailer_without_exposing_it");
 Outgoing qr;qr.nonce=nonce;RemoteResult rr;rr.nonce=nonce;rr.id=id;row(bindResponse(qr,rr,nonce,id,true)&&!bindResponse(qr,rr,nonce,"ff00aa",true)&&!bindResponse(qr,rr,nonce,id,false),"mailbox_bound_to_registered_id_nonce_revision");
 row(!canConfirm(Phase::requesting,true,true)&&!canConfirm(Phase::proposed,false,true),"remote_result_never_executes_without_confirm");
 auto env=cliEnv(depPortable::fixturePaths());std::wstring envData(env.data(),env.size());row(envData.find(L"GIT_CEILING_DIRECTORIES=")!=envData.npos&&envData.find(L"GIT_CONFIG_GLOBAL=NUL")!=envData.npos,"bounded_git_context");
 auto isoCmd=cliArgs(Operation::gitIsolation,nonce,order,"");row(isoCmd.size()==6&&isoCmd[3]==folder(nonce)&&isoCmd[4]==L"rev-parse"&&isoCmd[5]==L"--is-inside-work-tree","check_actual_git_isolation_in_single_request_folder");
 row(lineSchema("BS5|"+nonce+"|close_test_window|-",nonce,order).rec==Rec::invalid,"image_cannot_switch_write_to_close");
 row(lineSchema("BS5|"+nonce+"|write_test_text|Bloc",nonce,L"Cerrá el Bloc").rec==Rec::invalid,"image_cannot_switch_close_to_write");
 row(!intentAllows(L"No cierres el Bloc",Rec::close)&&!intentAllows(L"Escribí NUBE y cerrá",Rec::close),"negative_or_mixed_order_no_action");

 // Exercise the same frame-loop policy with a deterministic clock; no COM or WGC.
 {using O=std::optional<int64_t>;
  uint64_t wall{};unsigned dropped{},pauses{},maxStep{};bool active=true;
  auto clock=[&](){return wall;};auto alive=[&](){return active;};
  auto ts=[](O const& o){return *o;};auto now=[](){return int64_t(1100);};
  auto nap=[&](DWORD ms){++pauses;maxStep=(std::max)(maxStep,unsigned(ms));wall+=ms;};
  auto drop=[&](O& o){++dropped;o.reset();};
  FrameProbe d;auto f=firstFresh(d,1000,alive,clock,[](){return O(1000);},ts,now,nap,drop);
  row(f&&*f==1000&&d.polls==1&&!d.empty&&!pauses,"immediate_initial_frame_without_notification");
  d={};wall=0;pauses=0;dropped=0;unsigned reads=0;auto sequence=[&]()->O{
   switch(++reads){case 1:return {};case 2:return 999;case 3:return 1101;default:return 1030;}};
  f=firstFresh(d,1000,alive,clock,sequence,ts,now,nap,drop);
  row(f&&*f==1030&&d.polls==4&&d.empty==1&&d.prior==1&&d.future==1&&dropped==2&&pauses==3,"stale_future_discarded_then_fresh");
  auto fails=[&](auto pull,auto ok,HRESULT err){try{(void)firstFresh(d,1000,ok,clock,pull,ts,now,nap,drop);return false;}catch(hresult_error const& e){return e.code()==err;}};
  d={};wall=0;dropped=0;maxStep=0;
  row(fails([](){return O{};},alive,HRESULT_FROM_WIN32(ERROR_TIMEOUT))&&wall==FrameLimit&&maxStep==FrameStep&&d.polls==200&&!d.hasStamp&&d.empty==200,"static_no_frames_bounded_no_fallback");
  d={};wall=0;dropped=0;
  row(fails([](){return O(993);},alive,HRESULT_FROM_WIN32(ERROR_TIMEOUT))&&wall==FrameLimit&&d.prior==200&&dropped==200,"static_cached_only_never_authorizes");
  d={};wall=0;dropped=0;
  row(fails([](){return O{};},[&](){return wall<50;},HRESULT_FROM_WIN32(ERROR_CANCELLED))&&wall==50&&d.polls==2,"revoke_between_polls_cancels_unlike_timeout");
  d={};wall=0;dropped=0;
  row(fails([&](){wall=FrameLimit;return O(1010);},alive,HRESULT_FROM_WIN32(ERROR_TIMEOUT))&&dropped==1,"late_frame_released_without_publication");
  d={};wall=0;dropped=0;active=true;
  row(fails([&](){active=false;return O(1010);},alive,HRESULT_FROM_WIN32(ERROR_CANCELLED))&&dropped==1,"revocation_during_pull_releases_frame");
 }


 const std::string formatterOutput="== Task 1abc23 done in 1 min ("+path+")\nAzul's answer:\nBS5|aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa|write_test_text|NUBE-42\n\n";
 auto wh=[&](std::string raw,DWORD exit=0){return classifyWait(raw,id,nonce,path,order,exit).why;};
 row(wh(formatterOutput)==Why::ok&&classifyWait(formatterOutput,id,nonce,path,order).c.text==L"NUBE-42","formatter_report_synthetic_exact_directory_fixture");
 row(wh("Still running after 3 min: "+id+" ("+path+", 3 min). Call wait again to keep waiting.\n")==Why::cliTimeout,"actual_wait_timeout_form_unique_reason");
 row(wh("Still running after 3 min: 999999 (x, 3 min).\n")==Why::wrongID,"wrong_timeout_job_rejected");
 row(wh("No tasks to wait for. Start one with: <mock>\n")==Why::consumed&&wh("No task "+id+".\n",1)==Why::notFound,"consumed_distinct_from_missing");
 row(wh(report("badbad",line,path))==Why::wrongID&&wh(report(id,line,path+"x"))==Why::cwd,"ID_and_workdir_distinct");
 row(wh(report(id,"BS5|"+otherNonce+"|write_test_text|NUBE-42",path))==Why::nonce,"completed_response_wrong_nonce");
 row(wh(report(id,"{} "+nonce,path))==Why::version&&wh(report(id,"BS5|"+nonce+"|unsupported|-",path))==Why::schema,"schema_vs_version");
 row(wh(exact,3)==Why::cliExit&&wh("")==Why::empty&&wh("bad\n")==Why::header,"nonzero_empty_header_distinct_from_timeout");
 row(wh("== Task "+id+" failed (exit 2) in 10 s ("+path+")\n\n")==Why::notDone&&wh(report(id,line+"\nmore",path))==Why::trailer,"nonfinal_and_extra_report_content_fail_closed");
 auto foreign=formatterOutput;foreign.replace(foreign.find("Azul's answer"),13,"Other's answer");row(wh(foreign)==Why::answer,"expected_report_actor_only");
 row(BridgeWaitSeconds==180&&WaitProcessLimit==195000&&RequestTotalLimit==240000&&ConfirmLimit==30000,"bounded_distinct_wait_request_confirm_clocks");
 row(!validProposal(p,t,13,1200,true)&&!canConfirm(Phase::requesting,true,true)&&!validProposal(p,t,12,1235,true),"late_response_never_arms_changed_request_or_confirms");

 
 row(folder(nonce)==folder(otherNonce)&&imageRelative(nonce)!=imageRelative(otherNonce),"fixed_workspace_unique_png_per_request");
 row(imageRelative(nonce)==L"Actual/Fotograma-"+wide(nonce)+L".png"&&delegate.back().find(imageRelative(nonce))!=std::wstring::npos&&delegate.back().find(imageRelative(otherNonce))==std::wstring::npos,"exact_relative_active_png_no_old_path");
 row(!acceptedID(signedReceipt,path+"other").size()&&waitAnswer(exact,id,otherNonce,path,order).rec==Rec::invalid,"stable_cwd_never_replaces_request_nonce");
 row(deltaMs(100,110,1000)==10.&&deltaMs(111,110,1000)<0&&deltaMs(0,110,1000)<0&&deltaMs(100,110,0)<0,"same_clock_missing_or_reversed_not_zero");
 Timing demo{};demo.click=100;demo.proposal=600;demo.confirm=800;demo.verified=865;row(deltaMs(demo.click,demo.proposal,1000)==500.&&deltaMs(demo.confirm,demo.verified,1000)==65.,"total_excludes_human_confirmation_delay");
 row(ConfirmLimit==30000&&!validProposal(p,t,12,1235,true)&&!canConfirm(Phase::requesting,true,true),"visible_countdown_does_not_extend_authorization");
 
 {using namespace voice7;
 row(voiceMode==Mode::txt&&!audio(Mode::txt)&&caption(Mode::txt)&&!bus,"silent_by_default_no_worker_audio_or_microphone");
 row(audio(Mode::voice)&&!caption(Mode::voice)&&audio(Mode::both)&&caption(Mode::both),"three_modes_text_voice_both_independent");
 row(!queue(nullptr,Mode::txt,Phrase::test,{})&&!bus,"text_mode_cannot_start_backend");
 row(safeLiteral(L"LUZ-22")&&safeLiteral(L"NUBE-42")&&!safeLiteral(L"LUZ-10000")&&!safeLiteral(L"XX-22"),"bounded_synthetic_spoken_codes_only");
 auto data=phrase(Phrase::write,L"privado-123");row(data.find(L"privado")==data.npos&&data.find(L"panel")!=data.npos&&phrase(Phrase::write,L"LUZ-22").find(L"LUZ-22")!=data.npos,"no_arbitrary_input_spoken");
 row(phrase(Phrase::write,L"<speak>fake</speak>").find(L"<")==std::wstring::npos&&phrase(Phrase::write,L"sk-muestra").find(L"sk-")==std::wstring::npos,"no_markup_or_credential_like_literal");
 row((SayFlags&SPF_ASYNC)&&(SayFlags&SPF_PURGEBEFORESPEAK)&&(SayFlags&SPF_IS_NOT_XML),"async_replace_plain_text_only");
 Slot q;q.replace(Cmd::say,Phrase::write,L"LUZ-22");auto first=q.latest;q.replace(Cmd::say,Phrase::close);row(!q.current(first)&&q.current(q.latest)&&q.latest.p==Phrase::close,"latest_line_replaces_old_no_queue_growth");
 auto old=q.latest;q.replace(Cmd::purge);row(!q.current(old)&&q.latest.p==Phrase::none,"disable_revoke_cancel_and_new_request_invalidate_pending_speech");
 q.replace(Cmd::say,Phrase::write,L"DO-NOT-REPEAT");row(phrase(q.latest.p).find(L"DO-NOT-REPEAT")==std::wstring::npos,"unsafe_speech_argument_never_enters_mailbox");auto stale=q.latest;q.replace(Cmd::stop);row(!q.current(stale),"shutdown_discards_stale_utterance");
 row(!canConfirm(Phase::requesting,true,true)&&!canConfirm(Phase::proposed,false,true)&&canConfirm(Phase::proposed,true,true),"audio_never_confirms_or_changes_action_permission");
 row(resolveFailure(Mode::both,true)==Mode::txt&&resolveFailure(Mode::voice,true)==Mode::txt&&caption(resolveFailure(Mode::voice,true)),"reported_backend_failure_restores_visible_text");
 row(resolveFailure(Mode::both,false)==Mode::both&&resolveFailure(Mode::txt,true)==Mode::txt&& !canConfirm(Phase::requesting,true,true),"stale_error_cannot_change_current_permission_or_mode");
 row(!bus&&phrase(Phrase::none).empty()&&!phrase(Phrase::uncertain).empty(),"silence_and_fixed_failure_caption_without_backend");
 }

 {const auto visual=Purpose::question;const std::wstring question=L"¿Qué texto ves en este Bloc?";
 const auto schema="BS8|"+nonce+"|";const auto record=schema+"answer|Veo el texto FARO-57.";
 auto rd=[&](std::string const& body){return classifyWait(report(id,body,path),id,nonce,path,question,0,visual);};
 auto rr0=rd(record);row(rr0.why==Why::ok&&rr0.c.rec==Rec::answer&&rr0.c.text==L"Veo el texto FARO-57.","Q01_visual_bound_single_answer");
 row(rd(schema+"clarify|-").c.rec==Rec::clarify&&rd(schema+"deny|-").c.rec==Rec::deny,"Q02_bounded_clarify_or_deny");
 row(rd(line).why==Why::version&&rd(schema+"close_test_window|-").why==Why::schema&&rd(schema+"write_test_text|NUBE-42").why==Why::schema,"Q03_action_protocol_unavailable_from_question");
 row(classifyWait(report(id,record,path),id,nonce,path,order).why==Why::version,"Q04_question_protocol_unavailable_from_action");
 row(rd(schema+"answer|Cerrá el Bloc.").c.rec==Rec::answer&&!canConfirm(Phase::proposed,true,true,visual),"Q05_imperative_in_answer_stays_inert_even_with_confirm");
 row(rd(record+"|algo").why==Why::schema&&rd(record+"\nINJECT").why==Why::trailer,"Q06_no_extra_fields_or_lines");
 row(rd(schema+"answer|").why==Why::schema&&rd(schema+"answer|"+std::string(201,'x')).why==Why::schema&&rd(schema+"answer|"+std::string(200,'x')).why==Why::ok,"Q07_response_length_bound");
 row(rd(schema+"answer|X\tY").why==Why::schema&&rd(schema+"answer|"+std::string("\xC0\x80")).why==Why::schema&&!answerText(L"X\u202eY"),"Q08_no_controls_bidi_or_invalid_UTF8");
 row(rd(schema+"answer|<speak>datos</speak>").why==Why::schema&&!answerText(L"Un token sk-EJEMPLO"),"Q09_plain_text_no_markup_or_obvious_key");
 row(classifyWait(report(id,record,path),id,otherNonce,path,question,0,visual).why==Why::nonce&&classifyWait(report("555555",record,path),id,nonce,path,question,0,visual).why==Why::wrongID,"Q10_other_nonce_or_receipt_denied");
 row(classifyWait(report(id,record,path+"X"),id,nonce,path,question,0,visual).why==Why::cwd,"Q11_exact_project");
 auto qo=cliArgs(Operation::delegate,nonce,question,"",visual);row(qo.size()==8&&qo.back().find(imageRelative(nonce))!=std::wstring::npos&&qo.back().find(imageRelative(otherNonce))==std::wstring::npos&&qo.back().find(L"BS5|")==std::wstring::npos&&qo.back().find(L"BS8|")!=std::wstring::npos,"Q12_prompt_only_current_image_and_readonly_schema");
 row(cliArgs(Operation::wait,nonce,question,id,visual)==cliArgs(Operation::wait,nonce,order,id),"Q13_exact_one_wait_unchanged");
 Target typed=t;typed.lines=1;typed.chars=7;typed.clean=false;typed.dirty=true;row(requestStamp(visual,typed,typed)&&!requestStamp(Purpose::action,typed,typed),"Q14_own_unsaved_text_accepted_only_for_question");
 auto mod=typed;mod.chars++;row(!requestStamp(visual,typed,mod),"Q15_changed_document_shape");
 mod=typed;mod.lines=2;row(!questionDocument(mod),"Q16_multiline_rejected");mod=typed;mod.chars=129;row(!questionDocument(mod),"Q17_no_large_documents");
 mod=typed;mod.edit=(HWND)UINT_PTR(123);row(!requestStamp(visual,typed,mod),"Q18_identical_content_other_window_rejected");mod=typed;OffsetRect(&mod.er,2,0);row(!requestStamp(visual,typed,mod),"Q19_geometry_change_rejected");
 Outgoing qa;qa.nonce=nonce;qa.purpose=visual;RemoteResult qr8;qr8.id=id;qr8.nonce=nonce;qr8.purpose=visual;
 row(bindResponse(qa,qr8,nonce,id,true)&&!bindResponse(qa,qr8,nonce,id,false),"Q20_revoke_close_changed_revision_or_expiry_invalidates");
 qr8.purpose=Purpose::action;row(!bindResponse(qa,qr8,nonce,id,true),"Q21_request_kind_binding");
 row(qPermit(true,true,true,false,false)&&!qPermit(true,true,false,false,false)&&!qPermit(false,true,true,false,false)&&!qPermit(true,false,true,false,false),"Q22_per_question_consent_window_and_focus");
 row(!qPermit(true,true,true,true,false)&&!qPermit(true,true,true,false,true),"Q23_no_duplicate_or_revoked_question");
 auto z=voice7::phrase(voice7::Phrase::visualAnswer,L"Leo LUNA-56.");row(z.find(L"LUNA-56")!=z.npos&&voice7::phrase(voice7::Phrase::visualAnswer,L"X|Y").empty(),"Q24_validated_single_line_answer_only");
 voice7::Slot slot;slot.replace(voice7::Cmd::say,voice7::Phrase::visualAnswer,L"Prueba NUBE.");
 auto cue=slot.latest;slot.replace(voice7::Cmd::purge);row(std::wstring_view(cue.answer)==L"Prueba NUBE."&&!slot.latest.answer[0]&&!slot.current(cue),"Q25_revoke_removes_old_answer_from_speech_queue");
 row(!chat&&!owned.handle&&!voice7::bus,"Q26_no_GUI_network_audio_or_capture_in_selftests");
 }

 {using namespace mark9;RECT mon{0,0,1920,1080},ed{120,100,800,790},first{};
 row(plan(ed,mon,96,first)&&inside(ed,first)&&first.right<ed.right&&first.top>ed.top,"M01_arrow_strictly_inside_native_editor");
 RECT high{};row(plan(ed,mon,144,high)&&high.right-high.left>first.right-first.left&&inside(ed,high),"M02_scale_144dpi_remains_inside");
 RECT leftMon{-1920,0,0,1080},negative{-1800,20,-1200,700},neg{};
 row(plan(negative,leftMon,120,neg)&&inside(negative,neg)&&neg.right<0,"M03_negative_monitor_coordinates");
 RECT clipped{-4,60,500,390};row(!plan(clipped,mon,96,neg),"M04_cross_monitor_or_clipped_hides");RECT tiny{1,1,12,10};
 row(!plan(tiny,mon,96,neg)&&!plan(ed,mon,0,neg)&&!plan(ed,mon,900,neg),"M05_uncertain_bounds_dpi_fail_closed");
 auto moved=ed;OffsetRect(&moved,80,60);RECT dest{};row(plan(moved,mon,96,dest)&&dest.left-first.left==80&&dest.top-first.top==60,"M06_reanchor_same_window_after_move");
 Stability st;row(!st.tick(ed,96)&&st.tick(ed,96)&&!st.tick(moved,96)&&st.tick(moved,96),"M07_two_stable_samples_after_motion");
 st.clear();row(!st.tick(moved,96)&&!st.tick(moved,144)&&st.tick(moved,144),"M08_hide_on_drag_and_DPI_changed");
 RECT oc{300,220,380,320},adjoining{ed.right,ed.top,ed.right+20,ed.bottom};
 row(crosses(ed,oc)&&!crosses(ed,adjoining)&&!mayDraw(true,true,true,false,true,false,false),"M09_occluded_hidden_adjoining_not_overlap");
 row(!mayDraw(true,true,false,true,true,false,false)&&!mayDraw(true,true,true,true,true,true,false),"M10_other_foreground_or_drag_hidden");
 row(!mayDraw(true,false,true,true,true,false,false)&&!mayDraw(false,true,true,true,true,false,false)&&!mayDraw(true,true,true,true,true,false,true),"M11_replacement_stop_revoke_denied");
 row(mayDraw(true,true,true,true,true,false,false)&&!mayDraw(true,true,true,true,false,false,false),"M12_only_live_stable_visible_confirmed_geometry");
 row(timeOK(1000,1000)&&timeOK(1000,20999)&&!timeOK(1000,21000)&&!timeOK(1000,999),"M13_session_20s_monotonic_expires");
 row((Ex&WS_EX_TRANSPARENT)&&(Ex&WS_EX_LAYERED)&&(Ex&WS_EX_NOACTIVATE)&&!(Ex&WS_EX_TOPMOST)&&(Style&WS_DISABLED)&&(PositionFlags&SWP_NOACTIVATE),"M14_nonactivating_disabled_layered_hit_through_styles");
 row(overlayProc(nullptr,WM_NCHITTEST,0,0)==HTTRANSPARENT&&overlayProc(nullptr,WM_MOUSEACTIVATE,0,0)==MA_NOACTIVATE,"M15_hit_test_pass_through_no_activation");
 auto z=t;z.born.dwLowDateTime++;row(!identity(t,z),"M16_new_birth_rejects_identical_window_handles");
 row(!session.armed&&!session.shown&&!session.glyph&&phase==Phase::initial&&!remoteBusy&&!voice7::bus,"M17_no_marker_timer_GUI_Bridge_or_audio_at_start");
 }

 {const auto open=Purpose::launch;const std::wstring note=L"Abrí el Bloc de notas",calc=L"Abrí la Calculadora";
 const std::string pfx="BS10|"+nonce+"|";auto an=[&](std::string body,std::wstring const& req){return classifyWait(report(id,body,path),id,nonce,path,req,0,open);};
 row(launchIntent(note)==Rec::openNote&&launchIntent(L"Por favor abrí Notepad.")==Rec::openNote,"A01_note_and_explicit_alias");
 row(launchIntent(calc)==Rec::openCalc&&launchIntent(L"Open Calculator")==Rec::openCalc,"A02_calc_fixed_intent_only");
 row(!allowedApp(launchIntent(L"No abras Calculadora"))&&!allowedApp(launchIntent(L"Abrí Bloc y Calculadora")),"A03_no_negative_or_mixed");
 row(!allowedApp(launchIntent(L"Abrí powershell.exe"))&&!allowedApp(launchIntent(L"Abrí el Bloc con archivo"))&&!allowedApp(launchIntent(L"Abrí C:\\Windows")),"A04_no_paths_shell_or_arguments");
 row(an(pfx+"open_app|notepad",note).c.rec==Rec::openNote&&an(pfx+"open_app|calculator",calc).c.rec==Rec::openCalc,"A05_exact_allowlist_two_apps");
 row(an(pfx+"open_app|calculator",note).why==Why::schema&&an(pfx+"open_app|notepad",calc).why==Why::schema,"A06_cross_app_mismatch");
 row(an(pfx+"clarify|-",calc).c.rec==Rec::clarify&&an(pfx+"deny|-",note).c.rec==Rec::deny,"A07_clarification_and_denial_no_effect");
 row(an(pfx+"open_app|calc.exe /x",calc).why==Why::schema&&an(pfx+"open_app|calculator|more",calc).why==Why::schema&&an(pfx+"open_app|anything",note).why==Why::schema,"A08_no_opaque_commands_extra_fields");
 row(an("BS5|"+nonce+"|close_test_window|-",note).why==Why::version&&an("BS8|"+nonce+"|answer|test",note).why==Why::version,"A09_wrong_protocol_blocked");
 row(an("BS10|"+otherNonce+"|open_app|notepad",note).why==Why::nonce&&classifyWait(report("eeeeee",pfx+"open_app|notepad",path),id,nonce,path,note,0,open).why==Why::wrongID,"A10_wrong_nonce_or_id_blocked");
 auto direct=cliArgs(Operation::delegate,nonce,calc,"",open);
 row(direct.size()==8&&direct[6]==folder(nonce)&&direct.back().find(imageRelative(nonce))==std::wstring::npos&&direct.back().find(L"BS10|")!=std::wstring::npos&&direct.back().find(L"BS5|")==std::wstring::npos,"A11_text_only_cwd_and_prompt_no_image");
 row(cliArgs(Operation::delegate,nonce,L"Abrí cmd","",open).empty()&&cliArgs(Operation::wait,nonce,calc,id,open)==cliArgs(Operation::wait,nonce,order,id),"A12_unknown_app_no_delegate_and_exact_single_wait");
 Outgoing rq;rq.purpose=open;rq.nonce=nonce;rq.id=id;rq.order=calc;rq.gen=10;rq.expire=1000;LaunchOffer of{Rec::openCalc,nonce,id,10,500};
 row(validOpen(of,rq,450,10,true,true)&&!validOpen(of,rq,450,10,false,true)&&!validOpen(of,rq,450,10,true,false),"A13_separate_human_consent_and_focus");
 row(!validOpen(of,rq,500,10,true,true)&&!validOpen(of,rq,450,11,true,true),"A14_expired_or_revoked");
 rq.order=note;row(!validOpen(of,rq,400,10,true,true),"A15_edited_request_invalidates");rq.order=calc;rq.purpose=Purpose::question;
 row(!validOpen(of,rq,450,10,true,true)&&!canConfirm(Phase::openProposed,true,true,open),"A16_open_never_enables_editor_write_confirm");
 row(calc10::safeBefore(true,S_OK,PES_TERMINATED,false)&&!calc10::safeBefore(true,S_OK,PES_TERMINATED,true),"A17_existing_frame_refuses_activation");
 row(!calc10::safeBefore(true,S_OK,PES_RUNNING,false)&&!calc10::safeBefore(true,S_OK,PES_SUSPENDED,false)&&!calc10::safeBefore(true,S_OK,PES_UNKNOWN,false),"A18_running_suspended_unknown_refused");
 row(!calc10::safeBefore(false,S_OK,PES_TERMINATED,false)&&!calc10::safeBefore(true,E_ACCESSDENIED,PES_TERMINATED,false),"A19_inconclusive_package_or_state_refused");
 FILETIME pre{100,0},post{200,0},newborn{150,0},older{99,0};row(calc10::bornNew(newborn,pre,post)&&!calc10::bornNew(older,pre,post),"A20_reused_process_creation_rejected");
 row(calc10::modernPair(true,true,true,true,true,true,true)&&!calc10::modernPair(true,true,false,true,true,true,true)&&!calc10::modernPair(true,true,true,false,true,true,true),"A21_frame_core_unique_matching_PID");
 row(!calc10::modernPair(true,true,true,true,false,true,true)&&!calc10::modernPair(true,true,true,true,true,false,true)&&!calc10::modernPair(true,true,true,true,true,true,false),"A22_invisible_cloaked_or_foreign_root_not_verified");
 row(!calcBusy&&!launchOffer.until&&!owned.used&&!panel,"A23_no_launch_GUI_network_or_audio_in_selftest");
 }

 {using namespace calc10;row(knownExe(L"CalculatorApp.exe")&&!knownExe(L"Other.exe")&&!knownExe(L"x\\CalculatorApp.exe"),"A24_only_documented_exact_entry_binary");
 row(allowedPreflight(true,E_NOTIMPL,PES_UNKNOWN,Presence::absent,false)&&!allowedPreflight(true,E_NOTIMPL,PES_UNKNOWN,Presence::present,false),"A25_E_NOTIMPL_requires_verified_process_absence");
 row(!allowedPreflight(true,E_NOTIMPL,PES_UNKNOWN,Presence::unknown,false)&&!allowedPreflight(true,E_ACCESSDENIED,PES_UNKNOWN,Presence::absent,false),"A26_WMI_uncertain_and_privilege_errors_block");
 row(!allowedPreflight(true,S_OK,PES_SUSPENDED,Presence::absent,false)&&!allowedPreflight(true,E_NOTIMPL,PES_UNKNOWN,Presence::absent,true),"A27_state_and_preexisting_frame_take_precedence");
 Outgoing q0;q0.purpose=Purpose::launch;q0.nonce=nonce;q0.id=id;q0.gen=1;q0.expire=1000;q0.order=L"Abrí el Bloc";LaunchOffer stale{Rec::openNote,nonce,"000000",1,500};
 row(!validOpen(stale,q0,200,1,true,true),"A28_saved_offer_must_match_accepted_job_ID");}
 row(voice7::phrase(voice7::Phrase::offerCalc).find(L"Confirmá")!=std::wstring::npos&&voice7::phrase(voice7::Phrase::offerNote).find(L"Bloc de notas")!=std::wstring::npos,"A29_spoken_offer_names_only_local_fixed_apps");
 row(voice7::phrase(voice7::Phrase::openedCalc,L"ignored").find(L"ignored")==std::wstring::npos&&!voice7::bus,"A30_confirmation_audio_no_tool_output_or_action");
{using namespace calc11;
row(number(L"Se muestra 0")==0&&number(L"Display is 42")==42&&number(L"17")==17,"C01_ES_EN_plain_decimal_local_only");
row(number(L"01")==-1&&number(L"Calculator 45")==-1&&number(L"254")==-1&&number(L"-8")==-1&&number(L" 7")==-1,"C02_reject_ambiguous_value");
row(policy(Purpose::calcQ,10)&&policy(Purpose::calcQ,99)&&!policy(Purpose::calcQ,9)&&!policy(Purpose::calcQ,100),"C03_only_two_digit_visual_fixture");
row(policy(Purpose::digit,0)&&!policy(Purpose::digit,7)&&!policy(Purpose::question,0),"C04_digit_requires_initial_zero");
Crop11 c{HWND(1),{92,92,408,408},{100,100,400,400},{120,145,340,200}};RECT result{};
row(crop11(c,300,300,result)&&result.left==20&&result.top==45&&result.right==240&&result.bottom==100,"C05_DWM_correct_screen_to_pixel_display_only");
row(crop11(c,316,316,result)&&result.left==28&&result.top==53,"C06_outer_correct_screen_to_pixel_display_only");
row(!crop11(c,1024,768,result),"C07_no_size_mapping_no_frame");
auto dup=c;dup.outer={99,100,399,400};row(!crop11(dup,300,300,result),"C08_ambiguous_mapping_fail");
dup=c;dup.display={80,140,340,200};row(!crop11(dup,300,300,result),"C09_outside_frame_no_fallback_to_full");
dup=c;dup.display={125,145,126,146};row(!crop11(dup,300,300,result),"C10_tiny_box_no_capture");
dup=c;dup.frame=HWND(2);row(!sameCrop(dup,c),"C11_replacement_HWND_no_capture");
dup=c;OffsetRect(&dup.display,2,0);row(!sameCrop(dup,c)&&sameCrop(c,c),"C12_display_moved_refuse");
row(digitSchema("BS11|"+nonce+"|press_digit|7",nonce,L"Pulsá el 7").rec==Rec::seven,"C13_only_seven_schema");
row(digitSchema("BS11|"+nonce+"|press_digit|8",nonce,L"Pulsá el 7").rec==Rec::invalid&&digitSchema("BS11|"+nonce+"|press_digit|7",nonce,L"abrí algo").rec==Rec::invalid,"C14_other_digits_or_order_reject");
row(digitSchema("BS11|"+nonce+"|press_digit|7 extra",nonce,L"Pulsá el 7").rec==Rec::invalid&&digitSchema("BS11|"+std::string(32,'a')+"|press_digit|7",std::string(32,'b'),L"Pulsá el 7").rec==Rec::invalid,"C15_nonce_and_no_extra_text");
row(questionSchema("BS11|"+nonce+"|press_digit|7",nonce).rec==Rec::invalid&&digitSchema("BS8|"+nonce+"|answer|7",nonce,L"Pulsá el 7").rec==Rec::invalid,"C16_question_never_arms_action");
auto q=cliArgs(Operation::delegate,nonce,L"¿Qué número ves en el visor?","",Purpose::calcQ),d=cliArgs(Operation::delegate,nonce,L"Pulsá el 7","",Purpose::digit);
row(!q.empty()&&q.back().find(imageRelative(nonce))!=std::wstring::npos&&q.back().find(L"BS8|")!=std::wstring::npos&&q.back().find(L"UIA=")==std::wstring::npos,"C17_only_exact_image_job_no_value_metadata");
row(!d.empty()&&d.back().find(L"BS11|")!=std::wstring::npos&&d.back().find(L"No afirmes haber visto el botón")!=std::wstring::npos,"C18_proposal_not_evidence_of_button");
row(cliArgs(Operation::delegate,nonce,L"Otro pedido","",Purpose::digit).empty(),"C19_no_general_calculator_command");
row(sevenGate(true,true,true,true,true,true,true,true,1,2)&&!sevenGate(false,true,true,true,true,true,true,true,1,2)&&!sevenGate(true,false,true,true,true,true,true,true,1,2),"C20_explicit_distinct_focused_confirmation");
row(!sevenGate(true,true,true,true,true,true,true,true,2,2)&&!sevenGate(true,true,true,true,true,true,true,false,1,2)&&!sevenGate(true,true,true,true,true,true,false,true,1,2),"C21_timeout_duplicate_changed_target");
row(!sevenGate(true,true,false,true,true,true,true,true,1,2)&&!sevenGate(true,true,true,true,false,true,true,true,1,2)&&!sevenGate(true,true,true,true,true,false,true,true,1,2),"C22_session_job_nonce_gate");
row(!binding.active&&!binding.proc.h&&!calcMode&&!chatSeven&&!pickCalc,"C23_mock_suite_no_live_selection_or_effect");
}
{using namespace calc11;Diag d;row(addPid(d,1)&&addPid(d,2)&&d.processes==2,"K01_multiple_processes_admitted_as_candidates");
row(containsPid(d,2)&&!containsPid(d,3)&&!containsPid(d,0),"K02_only_matched_process_ids");row(!addPid(d,2)&&d.state==Scan::badRow,"K03_duplicate_enumerator_row_rejected");
row(exactlyVisible(1,false)&&!exactlyVisible(0,false)&&!exactlyVisible(2,false),"K04_one_visible_only_not_one_process");
row(!exactlyVisible(1,true),"K05_uncertain_visibility_blocks");d={};d.state=Scan::query;d.hr=WBEM_E_ACCESS_DENIED;row(detail(d).find(L"0x80041003")!=std::wstring::npos,"K06_WMI_denied_is_not_reported_closed");
d.state=Scan::ambiguous;row(detail(d).find(L"más de una ventana")!=std::wstring::npos,"K07_two_visible_has_distinct_diagnosis");
d={};d.processes=2;d.hidden=1;d.visible=1;row(exactlyVisible(d.visible,false)&&d.processes!=1,"K08_suspended_or_hidden_peer_not_a_second_target");
d={};for(DWORD i=1;i<=16;++i)addPid(d,i);row(!addPid(d,17)&&d.state==Scan::tooMany,"K09_bounded_process_result_no_guess");}

 {using namespace calc11;
 row(acceptedHeader(L"Header",1,UIA_TextControlTypeId,true,L"Modo de calculadora estándar"),"M01_live_ES_header_phrase");
 row(acceptedHeader(L"Header",1,UIA_TextControlTypeId,true,L"Modo de Calculadora Estándar")&&acceptedHeader(L"Header",1,UIA_TextControlTypeId,true,L"Standard Calculator mode"),"M02_fixed_ES_EN_exact_ordinal_ignore_case");
 row(!acceptedHeader(L"Header",1,UIA_TextControlTypeId,true,L"Modo de calculadora científica")&&!acceptedHeader(L"Header",1,UIA_TextControlTypeId,true,L"Scientific Calculator mode"),"M03_scientific_never_standard");
 row(!acceptedHeader(L"Header",1,UIA_TextControlTypeId,true,L"No es Modo de calculadora estándar")&&!acceptedHeader(L"Header",1,UIA_TextControlTypeId,true,L"Modo de calculadora estándar beta"),"M04_no_substring_or_unverified_suffix");
 row(!acceptedHeader(L"OtroId",1,UIA_TextControlTypeId,true,L"Estándar")&&!acceptedHeader(L"Header",2,UIA_TextControlTypeId,true,L"Estándar"),"M05_nav_item_and_duplicate_never_mode_evidence");
 row(!acceptedHeader(L"Header",1,UIA_ButtonControlTypeId,true,L"Standard")&&!acceptedHeader(L"Header",1,UIA_TextControlTypeId,false,L"Standard"),"M06_wrong_type_or_visibility_fails");}
 row(depPortable::pathSyntax(L"C:\\Fixture\\python.exe")&&depPortable::named(L"C:\\Fixture\\PYTHON.EXE",L"python.exe")&&!depPortable::named(L"C:\\Fixture\\powershell.exe",L"python.exe"),"portable_explicit_expected_leaf");
 row(!depPortable::pathSyntax(L"\\\\server\\share\\python.exe")&&!depPortable::pathSyntax(L"C:\\Fixture\\..\\python.exe")&&!depPortable::pathSyntax(L"C:\\Fixture;X\\python.exe")&&!depPortable::pathSyntax(L"C:\\Fixture\\python.exe:alt"),"portable_blocks_unc_traversal_path_injection_ads");
 row(!depPortable::fixturePaths().ready,"portable_fixture_cannot_launch_real_cli");
 row(!remoteBusy&&!owned.used&&boundID.empty(),"selftest_no_real_delegate_wait_or_Notepad");
 char str[130]{};auto k=sprintf_s(str,"TOTAL %d/%d PASS; MOCK BRIDGE ONLY; GUI/WGC/UIA NOT RUN.\r\n",n-bad,n);DWORD wrote{};WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),str,DWORD(k),&wrote,nullptr);return bad||n!=213?1:0;}
#include "PanelLienzo.h"
#include "Pruebas.h"
#include "PruebasEfecto134.h"
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR arg,int){if(arg&&*arg){
 if(transport132::fixtureArg(arg))return transport132::fixture(arg);
 if(!lstrcmpW(arg,L"--selftest")){portableFixtureMode=true;int base=selftest(),canvas=canvas13::tests(),extra=tests13::run(),transport=transport132::selftest();int effects=selftestEfecto134();return base||canvas||extra||transport||effects?1:0;}
 if(!lstrcmpW(arg,L"--revisar-bloqueo")){
  WinHandle lock;if(!flow13::session(lock))return 10;
  auto confirmAbandon=[](flow13::Record132 const& rec){const wchar_t* names[]={L"orden del Bloc",L"pregunta del Bloc",L"apertura",L"visor de Calculadora",L"propuesta del 7",L"lienzo"};auto detail=L"Pedido: "+std::wstring(names[unsigned(rec.purpose)])+L". ID remoto: "+(rec.id.empty()?std::wstring(L"no registrado"):wide(rec.id))+L".\n\n";return MessageBoxW(nullptr,(detail+L"Si continuás, archivamos la reserva local sin saber si terminó la tarea remota. Esto NO cancela la tarea, no repite el pedido ni recupera su respuesta. No vuelvas a enviar la misma orden. Las evidencias se conservan y los archivos sin identificar no se tocan. ¿Querés abandonar deliberadamente este pedido y descartar toda respuesta tardía?").c_str(),L"Abandonar un único pedido incierto",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES;};
  return flow13::discardLateReceipt(flow13::Local{},true,confirmAbandon);
 }
 if(!lstrcmpW(arg,L"--resolver-pendiente")){WinHandle session;return flow13::session(session)?flow13::discardLateReceipt():10;}
 if(!lstrcmpW(arg,L"--probe-uia-calculadora")){std::wstring result;int code=calc11::metadataProbe(result);auto msg=utf8(result)+ "\r\n";DWORD out{};WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),msg.data(),DWORD(msg.size()),&out,nullptr);return code;}
 if(!lstrcmpW(arg,L"--probe-ventana-calculadora")){calc11::Apartment11 a;std::wstring full,bin,path;calc11::Diag d;
 bool pkg=a.ok()&&calc10::registered(full)&&calc10::entryExecutable(full,bin,path);calc10::Pair pair;if(pkg)pair=calc11::uniqueWindows(full,bin,path,d);
 char message[432]{};int k=sprintf_s(message,"Package/manifest official=%s; exact-name processes=%u; matching frame/core=%u; hidden/minimized/cloaked=%u; verified visible=%u; selected PID=%lu; package/AUMID/binary/host/birth verified=%s; stage=%u; hr=0x%08lX; unique pair=%s. NO UIA, NO SCREEN, NO ACTIVATION, NO JOB.\r\n",pkg?"yes":"no",d.processes,d.matchingCore,d.hidden,d.visible,pair?d.selected:0,d.identityOK?"yes":"no",unsigned(d.state),(unsigned long)d.hr,pair?"yes":"no");DWORD wrote{};WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),message,DWORD(k),&wrote,nullptr);return pair?0:8;}
 if(!lstrcmpW(arg,L"--probe-calculadora")){calc10::Apartment a;std::wstring full,name,path;bool registered=SUCCEEDED(a.hr)&&calc10::registered(full);
 PACKAGE_EXECUTION_STATE st=PES_UNKNOWN;auto hr=registered?calc10::state(full,st):E_FAIL;
 bool exe=registered&&calc10::entryExecutable(full,name,path);auto presence=exe?calc10::processExists(name):calc10::Presence::unknown;
 char str[480]{};auto k=sprintf_s(str,"Exact Calculator package and App AUMID=%s; manifest entry executable=%s; exact-name local process check=%s; PackageExecutionState=0x%08lX (%d). NO ACTIVATION, NO WINDOW SCAN, NO JOB.\r\n",registered?"yes":"no",exe?(name==L"CalculatorApp.exe"?"CalculatorApp.exe":"Calculator.exe"):"unverified",presence==calc10::Presence::absent?"absent":presence==calc10::Presence::present?"present":"unknown",(unsigned long)hr,int(st));DWORD n{};WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),str,DWORD(k),&n,nullptr);return exe&&presence!=calc10::Presence::unknown?0:8;}
 if(!lstrcmpW(arg,L"--probe-voz")){const auto init=CoInitializeEx(nullptr,COINIT_MULTITHREADED);HRESULT hr=init;
  if(SUCCEEDED(hr)){hr=voice7::probe();CoUninitialize();}char m[180]{};int n=SUCCEEDED(hr)?sprintf_s(m,"SAPI/Helena es-ES: token + native class available. NO AUDIO, NO GUI, NO JOB.\r\n"):sprintf_s(m,"SAPI/Helena unavailable: 0x%08lX. NO AUDIO, NO GUI, NO JOB.\r\n",static_cast<unsigned long>(hr));
  DWORD nr{};WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),m,DWORD(n),&nr,nullptr);return FAILED(hr)?7:0;}return 2;}instance=inst;
 WinHandle exclusive;
 if(!flow13::session(exclusive)){MessageBoxW(nullptr,legacy133::message().c_str(),L"BlueSalamanca",MB_OK|MB_ICONINFORMATION);return 3;}
 WNDCLASSW wc{};wc.hInstance=inst;wc.lpfnWndProc=proc;wc.lpszClassName=WC;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_BTNFACE+1);
 if(!mark9::installClass()||!RegisterClassW(&wc))return 4;WNDCLASSW floatClass=wc;floatClass.lpszClassName=ChatClass;floatClass.lpfnWndProc=chatProc;
 if(!RegisterClassW(&floatClass))return 4;panel=CreateWindowExW(0,WC,L"BlueSalamanca · prototipo experimental · Bloc, Calculadora y lienzo",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,750,645,nullptr,nullptr,inst,nullptr);
 if(!panel)return 5;ShowWindow(panel,SW_SHOWNORMAL);UpdateWindow(panel);MSG msg{};BOOL ok;
 while((ok=GetMessageW(&msg,nullptr,0,0))>0){
  auto owner=msg.hwnd?GetAncestor(msg.hwnd,GA_ROOT):nullptr;
  if(owner&&(owner==panel||owner==chat)&&msg.message==WM_KEYDOWN){
   if(msg.wParam==VK_ESCAPE){
    if(phase==Phase::proposed)invalidate(L"Cancelado con Esc. No se aplicó la propuesta.");
    else if(phase==Phase::openProposed)dropOpen(L"Apertura cancelada.");
    else if(phase==Phase::requesting)abandonRemote(L"Cancelado. Se descartará la respuesta.");
    else if(phase==Phase::running)revoke();
    else if(mark9::session.armed)mark9::stop(L"Marca detenida.");
    continue;
   }
   if(msg.wParam==VK_TAB&&IsDialogMessageW(owner,&msg))continue;
  }
  TranslateMessage(&msg);DispatchMessageW(&msg);
 }
 voice7::join();if(ok<0)return 6;
 return switchCanvas?canvas13::run(inst):0;
}