#pragma once
#include <sapi.h>
#include <windows.h>
#include <winrt/base.h>
#include <atomic>
#include <string>
#include <string_view>
#include <cwchar>
namespace voice7{
enum class Mode{txt,voice,both};enum class Phrase{none,test,write,close,wrote,closed,clarify,deny,uncertain,visualAnswer,clarifyVisual,denyVisual,offerNote,offerCalc,openedNote,openedCalc,sevenOffer,sevenDone,expired};
enum class Cmd{purge,say,stop};
constexpr UINT failureMsg=WM_APP+91;
constexpr wchar_t Helena[]=LR"(HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Speech\Voices\Tokens\TTS_MS_ES-ES_HELENA_11.0)";
constexpr wchar_t Engine[]=L"{179F3D56-1B0B-42B2-A962-59B7EF59FE1B}";
bool audio(Mode m){return m==Mode::voice||m==Mode::both;}
Mode resolveFailure(Mode m,bool sameUtterance){return sameUtterance&&audio(m)?Mode::txt:m;}
bool caption(Mode m){return m==Mode::txt||m==Mode::both;}
bool safeLiteral(std::wstring_view v){
 auto pos=v.find(L'-');if(pos==v.npos||v.size()-pos-1<1||v.size()-pos-1>3)return false;
 auto w=v.substr(0,pos);if(w!=L"SOL"&&w!=L"LUZ"&&w!=L"NUBE"&&w!=L"AZUL"&&w!=L"MAR"&&w!=L"LUNA"&&w!=L"PRUEBA")return false;
 for(auto c:v.substr(pos+1))if(c<L'0'||c>L'9')return false;return true;}
std::wstring phrase(Phrase p,std::wstring_view code={}){
 switch(p){
 case Phrase::test:return L"Esta es la voz local de Blue Salamanca. Esta prueba no realiza ninguna acción.";
  case Phrase::write:if(safeLiteral(code))return L"Propongo escribir "+std::wstring(code)+L". Confirmá o cancelá.";
   return L"Propongo escribir el texto de prueba que ves en el panel. Confirmá o cancelá.";
 case Phrase::close:return L"Propongo cerrar el Bloc de prueba vacío. Confirmá o cancelá.";
 case Phrase::wrote:return L"Escritura verificada.";case Phrase::closed:return L"Cierre verificado.";
 case Phrase::clarify:return L"Necesito que aclares la orden. No se ejecutó nada.";
 case Phrase::deny:return L"No hay una propuesta para esta orden. No se ejecutó nada.";
 case Phrase::offerNote:return L"Propongo abrir el Bloc de notas. Confirmá o cancelá.";
 case Phrase::offerCalc:return L"Propongo abrir la Calculadora. Confirmá o cancelá.";
 case Phrase::openedNote:return L"Apertura nueva del Bloc de notas verificada.";
 case Phrase::openedCalc:return L"Apertura nueva de Calculadora verificada.";
  case Phrase::sevenOffer:return L"Propuesta disponible en el panel de Calculadora. Confirmá o cancelá.";
  case Phrase::sevenDone:return L"Pulsación verificada.";
  case Phrase::expired:return L"El permiso venció. No se hizo ningún cambio.";
  case Phrase::visualAnswer:return ::answerText(code)?L"Respuesta de Azul: "+std::wstring(code):std::wstring{};
 case Phrase::clarifyVisual:return L"No puedo distinguirlo bien en esta imagen. No realicé ninguna acción.";
 case Phrase::denyVisual:return L"No pude responder la pregunta con esta imagen. No realicé ninguna acción.";
 case Phrase::uncertain:return L"No se verificó el efecto. Revisá el estado del panel.";
 default:return{};}}
struct Cue{Cmd cmd=Cmd::purge;Phrase p=Phrase::none;wchar_t answer[::AnswerMax+1]{};uint64_t epoch{};};
struct Slot{Cue latest{};uint64_t revision{};
 uint64_t replace(Cmd cmd,Phrase p=Phrase::none,std::wstring_view text={}){
  latest={};latest.cmd=cmd;latest.epoch=++revision;if(cmd==Cmd::say){latest.p=p;if((p==Phrase::visualAnswer&&::answerText(text))||(p==Phrase::write&&safeLiteral(text))) wmemcpy(latest.answer,text.data(),text.size());}
  return revision;}
 bool current(Cue const& c)const{return c.epoch==revision&&latest.cmd==Cmd::say&&c.cmd==Cmd::say;}
};
struct ComStr{wchar_t* s{};~ComStr(){if(s)CoTaskMemFree(s);}};
HRESULT token(winrt::com_ptr<ISpObjectToken>& selected){
 HRESULT hr=CoCreateInstance(CLSID_SpObjectToken,nullptr,CLSCTX_INPROC_SERVER,__uuidof(ISpObjectToken),selected.put_void());if(FAILED(hr))return hr;
 hr=selected->SetId(nullptr,Helena,FALSE);if(FAILED(hr))return hr;
 winrt::com_ptr<ISpDataKey> attrs;hr=selected->OpenKey(L"Attributes",attrs.put());if(FAILED(hr))return hr;
 ComStr v,l,e;hr=attrs->GetStringValue(L"Vendor",&v.s);if(FAILED(hr))return hr;
 hr=attrs->GetStringValue(L"Language",&l.s);if(FAILED(hr))return hr;
 hr=selected->GetStringValue(L"CLSID",&e.s);if(FAILED(hr))return hr;
 if(!v.s||_wcsicmp(v.s,L"Microsoft")||!l.s||_wcsicmp(l.s,L"C0A")||!e.s||_wcsicmp(e.s,Engine))return E_ACCESSDENIED;
 return S_OK;}
HRESULT probe(){// Metadata/class factory only: no voice instance, no audio device, no Speak call.
 winrt::com_ptr<ISpObjectToken> t;auto hr=token(t);if(FAILED(hr))return hr;
 winrt::com_ptr<IClassFactory> f;return CoGetClassObject(CLSID_SpVoice,CLSCTX_INPROC_SERVER,nullptr,IID_IClassFactory,f.put_void());}
struct Bus{SRWLOCK lock=SRWLOCK_INIT;Slot slot;HANDLE wake{},thread{};HWND panel{};std::atomic<uint64_t> epoch{};
 bool set(Cmd cmd,Phrase p,std::wstring_view c){AcquireSRWLockExclusive(&lock);auto e=slot.replace(cmd,p,c);epoch.store(e);ReleaseSRWLockExclusive(&lock);return SetEvent(wake)!=FALSE;}
 Cue snapshot(){AcquireSRWLockShared(&lock);auto c=slot.latest;ReleaseSRWLockShared(&lock);return c;}
 bool same(Cue const& c){return c.cmd==Cmd::say&&epoch.load()==c.epoch;}
 void notify(Cue const& c,HRESULT e){AcquireSRWLockShared(&lock);DWORD pid{};if(slot.current(c)&&panel&&GetWindowThreadProcessId(panel,&pid)&&pid==GetCurrentProcessId())PostMessageW(panel,failureMsg,WPARAM(c.epoch),LPARAM(e));ReleaseSRWLockShared(&lock);}
};
constexpr DWORD SayFlags=SPF_ASYNC|SPF_PURGEBEFORESPEAK|SPF_IS_NOT_XML;
constexpr DWORD PurgeFlags=SPF_ASYNC|SPF_PURGEBEFORESPEAK;
DWORD WINAPI run(void* pv)noexcept{
 auto& b=*static_cast<Bus*>(pv);const HRESULT init=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 {winrt::com_ptr<ISpVoice> v;HANDLE complete{};Cue playing{};bool active=false;
  auto purge=[&](){if(v){auto hr=v->Speak(nullptr,PurgeFlags,nullptr);if(FAILED(hr)){v=nullptr;complete=nullptr;}active=false;}};
  try{for(;;){HANDLE events[2]={b.wake,complete};const bool monitor=active&&complete&&complete!=INVALID_HANDLE_VALUE;
   auto wr=WaitForMultipleObjects(monitor?2:1,events,FALSE,INFINITE);
   if(monitor&&wr==WAIT_OBJECT_0+1){SPVOICESTATUS st{};HRESULT hr=v->GetStatus(&st,nullptr);active=false;
    if(FAILED(hr)||FAILED(st.hrLastResult))b.notify(playing,FAILED(hr)?hr:st.hrLastResult);continue;}
   if(wr!=WAIT_OBJECT_0)break;auto c=b.snapshot();purge();
   if(c.cmd==Cmd::stop)break;if(c.cmd==Cmd::purge){v=nullptr;complete=nullptr;continue;}if(!b.same(c))continue;
   HRESULT hr=init;
   if(SUCCEEDED(hr)&&!v){winrt::com_ptr<ISpObjectToken> t;hr=token(t);
    if(SUCCEEDED(hr))hr=CoCreateInstance(CLSID_SpVoice,nullptr,CLSCTX_INPROC_SERVER,__uuidof(ISpVoice),v.put_void());
    if(SUCCEEDED(hr))hr=v->SetVoice(t.get());if(SUCCEEDED(hr)){complete=v->SpeakCompleteEvent();if(!complete||complete==INVALID_HANDLE_VALUE)hr=E_FAIL;}}
   if(FAILED(hr)){v=nullptr;complete=nullptr;b.notify(c,hr);continue;}if(!b.same(c))continue;
   auto words=phrase(c.p,c.answer);if(words.empty())continue;playing=c;
   hr=v->Speak(words.c_str(),SayFlags,nullptr);if(FAILED(hr)){b.notify(c,hr);v=nullptr;complete=nullptr;active=false;}else active=true;
  }}catch(...){b.notify(b.snapshot(),E_FAIL);}purge();
 }if(SUCCEEDED(init))CoUninitialize();return 0;}
Bus* bus=nullptr;
bool ensure(HWND h){if(bus){return WaitForSingleObject(bus->thread,0)==WAIT_TIMEOUT;}
 auto q=new(std::nothrow)Bus;if(!q)return false;q->panel=h;q->wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
 if(!q->wake){delete q;return false;}q->thread=CreateThread(nullptr,0,run,q,0,nullptr);if(!q->thread){CloseHandle(q->wake);delete q;return false;}bus=q;return true;}
bool queue(HWND h,Mode m,Phrase p,std::wstring_view c){if(!audio(m)||p==Phrase::none)return false;return ensure(h)&&bus->set(Cmd::say,p,c);}
void silence(){if(bus)bus->set(Cmd::purge,Phrase::none,{});}
void stopping(){if(bus){AcquireSRWLockExclusive(&bus->lock);bus->panel=nullptr;ReleaseSRWLockExclusive(&bus->lock);bus->set(Cmd::stop,Phrase::none,{});}}
void join(){auto q=bus;if(!q)return;stopping();if(WaitForSingleObject(q->thread,1500)==WAIT_OBJECT_0){CloseHandle(q->thread);CloseHandle(q->wake);delete q;bus=nullptr;}}
}
