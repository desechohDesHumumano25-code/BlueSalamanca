#pragma once
#include <mutex>
#include <memory>
#include <windowsx.h>
#include "Lienzo.h"

namespace canvas13 {
using namespace paint12;
using paint12::Phase;
using paint12::Rec;
using paint12::Choice;

constexpr int Ask=301,Consent=302,Cede=303,Take=304,SelectOrder=305;
constexpr UINT DoneMsg=WM_APP+51, AcceptedMsg=WM_APP+52;
constexpr UINT_PTR Heart=41;
HWND ui{},canvasWin{},orderCtl{},checkCtl{},askCtl{},cedeCtl{},takeCtl{},statusCtl{},offerCtl{};
Canvas doc;
Gate gate;
Plan plan;
Gesture pen;
Pt prev{};
bool busy=false, closing=false;
std::atomic<uint64_t> liveGen{1};
std::atomic<bool> shutting{false};
UINT_PTR timer{},timerSeq=500;
uint64_t drawEnd{},totalExpiry{},requestedAt{},approvedRevision{};
MotionPoint lastMotion{};
telemetry::Trace activeTrace{};
uint64_t traceGeneration{};
bool traceReady=false;
int approvedOrder=-1;
std::wstring submitted;

struct Work {
 Pixels data;
 std::wstring order;
 std::string n;
 uint64_t rev{},gen{},expires{};
 telemetry::Trace trace{};
 ~Work(){if(!data.empty())SecureZeroMemory(data.data(),data.size()*sizeof(uint32_t));}
};
struct Answer {
 Choice choice;
 std::string n,id,dispatchId;
 uint64_t gen{},rev{};
 std::wstring problem;
 telemetry::Trace trace{};
};
struct Receipt { std::string n,id; uint64_t gen{},rev{}; };
std::mutex mail;
Receipt registered;
Answer answer;
bool complete=false;

bool sameWorker(Receipt const& ticket,Answer const& r,bool done) {
 // A failed delegate can complete without a remote ID. That can release the
 // local worker but it can never grant a preview.
 return done&&ticket.gen&&ticket.gen==r.gen&&ticket.rev==r.rev&&hexNonce(ticket.n)&&ticket.n==r.n&&
        ticket.id==r.dispatchId&&((ticket.id.empty()&&!r.problem.empty())||asciiHex(ticket.id,6));
}
bool taskBound(Gate const& g,Receipt const& ticket,Answer const& r,uint64_t rev,uint64_t now,bool closed,bool foreground) {
 return !closed&&foreground&&g.p==Phase::wait&&!g.spent&&r.problem.empty()&&r.rev==rev&&
        sameWorker(ticket,r,true)&&bound(g,r.gen,r.n,r.id,rev,now);
}
void tell(std::wstring const& s){if(statusCtl)SetWindowTextW(statusCtl,s.c_str());}
void proposal(std::wstring const& s){if(offerCtl)SetWindowTextW(offerCtl,s.c_str());}
int selected(){return int(SendMessageW(orderCtl,CB_GETCURSEL,0,0));}
bool checked(){return checkCtl&&SendMessageW(checkCtl,BM_GETCHECK,0,0)==BST_CHECKED;}
bool consented(){return currentImage(checked(),approvedRevision,approvedOrder,doc.rev,selected());}
void forgetApproval(){
 approvedRevision=0;approvedOrder=-1;
 if(checkCtl)SendMessageW(checkCtl,BM_SETCHECK,BST_UNCHECKED,0);
}
void controls(){
 const bool free=!closing&&gate.p==Phase::human&&!busy;
 if(orderCtl)EnableWindow(orderCtl,free);
 if(checkCtl)EnableWindow(checkCtl,free);
 if(askCtl)EnableWindow(askCtl,free&&consented()&&doc.humanPixels>0);
 if(cedeCtl){
  EnableWindow(cedeCtl,!closing&&gate.p==Phase::preview&&!gate.spent);
  if(gate.p!=Phase::preview)SetWindowTextW(cedeCtl,L"Confirmar un trazo");
 }
 if(takeCtl)EnableWindow(takeCtl,!closing&&gate.p!=Phase::human);
}
void redraw(){if(canvasWin)InvalidateRect(canvasWin,nullptr,FALSE);}
void haltTimer(){if(timer&&ui)KillTimer(ui,timer);timer=0;}
telemetry::DrawEffect drawOutcome(bool checked,size_t count,size_t total){
 if(!checked||count>total||!total)return telemetry::DrawEffect::uncertain;
 if(!count)return telemetry::DrawEffect::unchanged;
 return count==total?telemetry::DrawEffect::complete:telemetry::DrawEffect::partial;
}
bool recordEffect(bool wasDraw,bool checked,size_t count,size_t total,uint64_t generation){
 const bool matched=traceReady&&traceGeneration==generation;bool recorded=!wasDraw;
 traceReady=false;traceGeneration=0;
 if(matched&&wasDraw){
  activeTrace.drawEffect=drawOutcome(checked,count,total);
  activeTrace.verified=activeTrace.drawEffect!=telemetry::DrawEffect::uncertain?telemetry::now():0;
  recorded=telemetry::effect(activeTrace,activeTrace.drawEffect!=telemetry::DrawEffect::uncertain);
 }
 activeTrace={};return recorded;
}
void back(std::wstring reason){
 const bool wasDraw=gate.p==Phase::draw;
 const auto count=plan.done,total=plan.cells.size();
 const auto generation=gate.gen;
 haltTimer();if(ui&&!busy)KillTimer(ui,Heart);
 pen.reset();forgetApproval();
 const bool ok=returnTurn(gate,doc,plan);
 liveGen.store(gate.gen);drawEnd=0;totalExpiry=0;lastMotion={};
 if(wasDraw)reason+=ok?L" Verificados "+std::to_wstring(count)+L" píxeles aplicados. El resto está intacto.":L" Resultado parcial incierto. Sin reintento.";
 if(busy)reason+=L" Podés dibujar. El pedido anterior sigue cerrándose y no podrá pintar.";
 if(!recordEffect(wasDraw,ok,count,total,generation))reason+=L" No se pudo registrar la traza de efecto.";
 proposal(L"Sin propuesta pendiente.");controls();redraw();tell(reason);
}
void revoke(std::wstring why){
 if(gate.p!=Phase::human)back(std::move(why));
 else{pen.reset();forgetApproval();controls();}
}
void heartbeat(){
 if(closing)return;
 const auto now=GetTickCount64();
 if(gate.p!=Phase::wait&&gate.p!=Phase::preview)return;
 if(now>=gate.expiry){back(L"Caducó el permiso. Sin trazo ni reintento.");return;}
 const auto left=(gate.expiry-now+999)/1000;
 if(gate.p==Phase::preview){
  auto label=L"Confirmar un trazo ("+std::to_wstring(left)+L" s)";
  SetWindowTextW(cedeCtl,label.c_str());
 }else{
  bool accepted=false;
  {std::lock_guard lock(mail);accepted=registered.gen==gate.gen&&registered.n==gate.nonce&&asciiHex(registered.id,6);}
  std::wstring line=accepted?L"Encargo aceptado. Esperando respuesta. ":L"Preparando y enviando el lienzo. ";
  line+=std::to_wstring((now-requestedAt)/1000)+L" s desde el pedido. Permiso restante "+std::to_wstring(left)+L" s. Esc recupera el turno.";
  tell(line);
 }
}
DWORD WINAPI remote(void* raw)noexcept{
 std::unique_ptr<Work> w(static_cast<Work*>(raw));
 Answer result;
 result.n=w->n; result.gen=w->gen; result.rev=w->rev;result.trace=w->trace;
 auto keepReceipt=[&](){return GetTickCount64()<w->expires;};
 auto valid=[&](){return !shutting.load()&&liveGen.load()==w->gen&&keepReceipt();};
 auto accepted=[&](std::string id){
  std::lock_guard lock(mail);
  if(registered.gen!=w->gen||registered.n!=w->n||!registered.id.empty()||!asciiHex(id,6))return;
  result.dispatchId=id;registered.id=std::move(id);
  PostMessageW(ui,AcceptedMsg,0,0);
 };
 auto apt=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 try {
  check_hresult(apt);
  auto reply=::requestCanvas(w->data,w->order,w->n,valid,keepReceipt,accepted,result.trace);
  result.choice=reply.choice;
  result.id=std::move(reply.id);
  result.problem=std::move(reply.problem);
 } catch(...) {result.problem=L"No se completó el pedido. Sin trazo ni reintento.";}
 if(SUCCEEDED(apt))CoUninitialize();
 w.reset();
 std::lock_guard lock(mail);
 if(result.id!=result.dispatchId||result.id.empty()){
  result.choice={};
  if(result.problem.empty())result.problem=L"Se descartó una respuesta sin recibo verificable. Sin trazo.";
 }
 answer=std::move(result);complete=true;
 PostMessageW(ui,DoneMsg,0,0);
 return 0;
}
MotionPoint sampleMotion(){
 POINT p{};if(GetForegroundWindow()!=ui||!GetCursorPos(&p))return {};
 return {p.x,p.y,true};
}
MotionPoint messageMotion(HWND h,LPARAM l){
 POINT p{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
 if(!ClientToScreen(h,&p))return {};
 return {p.x,p.y,true};
}
void startRequest(){
 if(!canAsk(gate,consented(),GetForegroundWindow()==ui&&GetFocus()==askCtl,doc.humanPixels>0,busy)||
    pen.painting||pen.consumed||closing)return;
 try {
  auto w=std::make_unique<Work>();
  w->trace=telemetry::begin("lienzo");
  lastMotion=sampleMotion();
  if(!lastMotion.known){tell(L"No se pudo verificar la referencia de movimiento. No se envía.");return;}
  requestedAt=GetTickCount64();w->expires=requestedAt+RequestTotalLimit;totalExpiry=w->expires;
  traceReady=false;traceGeneration=0;activeTrace={};
  w->order=orders[size_t(approvedOrder)];w->n=guidNonce();w->data=doc.px;
  w->trace.frame=telemetry::now();w->rev=doc.rev;
  forgetApproval();
  ++gate.gen;liveGen.store(gate.gen);gate.p=Phase::wait;gate.spent=false;
  gate.nonce=w->n;gate.id.clear();gate.stamp=doc.rev;gate.expiry=w->expires;w->gen=gate.gen;submitted=w->order;
  {std::lock_guard lock(mail);registered={w->n,{},w->gen,w->rev};answer={};complete=false;}
  if(!SetTimer(ui,Heart,500,nullptr)){back(L"Sin reloj local. No se envió.");return;}
  busy=true;controls();
  proposal(L"Esperando una propuesta. No autorizaste ningún trazo. Entrar al lienzo lo cancela.");
  heartbeat();
  auto raw=w.release();
  HANDLE th=CreateThread(nullptr,0,remote,raw,0,nullptr);
  if(!th){delete raw;busy=false;back(L"No se inició el pedido.");return;}
  CloseHandle(th);
 }catch(...){busy=false;back(L"No se preparó la imagen del lienzo. Sin envío.");}
}
bool offer(Answer const& r,Receipt const& rec){
 if(gate.p!=Phase::wait||gate.gen!=r.gen){
  KillTimer(ui,Heart);controls();
  tell(r.problem.empty()?L"El pedido anterior finalizó. Se descartó la respuesta y conservás el turno.":r.problem);return false;
 }
 gate.id=rec.id;
 const auto now=GetTickCount64();
 if(!r.problem.empty()){back(r.problem);return false;}
 if(!taskBound(gate,rec,r,doc.rev,now,closing,GetForegroundWindow()==ui)){
  back(L"Respuesta ajena, vencida o de otro estado del lienzo. Sin trazo.");return false;
 }
 if(r.choice.rec!=Rec::line){back(r.choice.rec==Rec::clarify?L"Azul pide aclaración. Sin trazo.":L"Azul no propuso un trazo verificable.");return false;}
 const auto decision=prepare(doc,r.choice.line,intent(submitted),plan);
 if(decision!=Prep::ok){
  back(decision==Prep::overlap?L"La línea tocaría píxeles previos. Se descartó sin cambios.":
       decision==Prep::noEffect?L"Esa línea ya estaba dibujada. Sin cambios.":L"Propuesta fuera del área o inválida.");return false;
 }
 gate.p=Phase::preview;gate.expiry=(std::min)(gate.expiry,now+uint64_t(ConfirmLimit));
 controls();redraw();
 const auto l=plan.line;
 proposal(L"VISTA PREVIA · línea "+std::wstring(colorName(l.ink))+L" ("+std::to_wstring(l.x)+L","+std::to_wstring(l.y)+L") → ("+std::to_wstring(l.u)+L","+std::to_wstring(l.v)+L"), escala 0–1000. El lienzo sigue intacto.");
 tell(L"Ya llegó la propuesta. Confirmá una sola línea o recuperá el turno con Esc, el botón o el mouse.");
 heartbeat();
 return gate.p==Phase::preview;
}
void received(){
 Answer r;Receipt rec;
 {
  std::lock_guard lock(mail);
  if(!busy||!sameWorker(registered,answer,complete))return;
  r=std::move(answer);rec=registered;complete=false;
 }
 r.trace.received=telemetry::now();
 busy=false;
 bool offered=false;
 const auto receivedAt=GetTickCount64();
 r.trace.discarded|=closing||gate.p!=Phase::wait||gate.gen!=r.gen||doc.rev!=r.rev||
  receivedAt>=gate.expiry||GetForegroundWindow()!=ui;
 if(!closing){
  try{offered=offer(r,rec);if(offered)UpdateWindow(canvasWin);}
  catch(...){back(L"No se pudo verificar la propuesta. Sin trazo.");}
 }
 const bool visible=offered&&!closing&&gate.p==Phase::preview&&gate.gen==r.gen;
 const bool traced=telemetry::present(r.trace,visible);
 if(visible){
  activeTrace=r.trace;traceGeneration=r.gen;traceReady=true;
  if(!traced)tell(L"Propuesta disponible; no se pudo guardar la traza de presentación.");
 }
 if(closing)DestroyWindow(ui);
}
void startStroke(){
 const auto now=GetTickCount64();Receipt r;
 {std::lock_guard lock(mail);r=registered;}
 const bool live=bound(gate,r.gen,r.n,r.id,doc.rev,now)&&r.rev==doc.rev&&plan.rev==doc.rev&&exact(doc,plan,0)&&!closing&&traceReady&&traceGeneration==gate.gen;
 // Re-sample after bitmap validation. Consent deadline and action budget are independent,
 // but both fit in the original request expiry. Never start with insufficient budget.
 auto motion=sampleMotion();
 if(!motion.known||!paint12::claimTimed(gate,GetFocus()==cedeCtl,GetForegroundWindow()==ui,live,totalExpiry,[](){return GetTickCount64();},drawEnd)){
  if(gate.p==Phase::preview)back(L"Consentimiento vencido, referencia inválida, lienzo distinto o tiempo de acción insuficiente. Sin trazo.");
  return;
 }
 lastMotion=motion;activeTrace.confirm=telemetry::now();
 haltTimer();KillTimer(ui,Heart);
 timer=++timerSeq;
 if(!SetTimer(ui,timer,60,nullptr)){back(L"No se pudo iniciar el trazo.");return;}
 controls();redraw();
 proposal(L"Trazo en curso. Sólo se modifica el lienzo local.");
 tell(L"Podés interrumpir entrando con el mouse, con Esc o con Recuperar turno.");
}
bool liveTimer(UINT_PTR active,UINT_PTR event,Phase p){return active&&active==event&&p==Phase::draw;}
void tick(UINT_PTR id){
 if(!liveTimer(timer,id,gate.p))return;
 const auto permitted=[&](){return turnLive(GetForegroundWindow()==ui,gate.gen==liveGen.load(),doc.rev==plan.rev,closing,GetTickCount64(),drawEnd);};
 if(!permitted()){back(L"Turno devuelto por caducidad, foco o revisión.");return;}
 if(!stepGuarded(doc,plan,(plan.cells.size()+47)/48,permitted)){back(L"Segmento no admitido o no verificable. Acción detenida.");return;}
 redraw();
 if(plan.done==plan.cells.size()){
  const bool ok=exact(doc,plan,plan.done);
  back(ok?L"VERIFICADO. Trazo completo. Turno humano.":L"Resultado inconcluso.");
 }
}
Pt at(HWND h,LPARAM l){RECT r{};GetClientRect(h,&r);if(!r.right||!r.bottom)return{-1,-1};int x=GET_X_LPARAM(l),y=GET_Y_LPARAM(l);if(x<0||y<0||x>=r.right||y>=r.bottom)return{-1,-1};return{x*W/r.right,y*H/r.bottom};}
void drawCanvas(HWND h){PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT r{};GetClientRect(h,&r);BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=W;bi.bmiHeader.biHeight=-H;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
 StretchDIBits(dc,0,0,r.right,r.bottom,0,0,W,H,doc.px.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
 if(gate.p==Phase::preview){auto l=plan.line;auto col=rgb(l.ink);auto pen0=CreatePen(PS_DASH,1,RGB((col>>16)&255,(col>>8)&255,col&255));if(pen0){auto old=SelectObject(dc,pen0);auto b=SetBkMode(dc,TRANSPARENT);auto a=norm(l.x,l.y),z=norm(l.u,l.v);
 MoveToEx(dc,a.x*r.right/W,a.y*r.bottom/H,nullptr);LineTo(dc,z.x*r.right/W,z.y*r.bottom/H);SetBkMode(dc,b);SelectObject(dc,old);DeleteObject(pen0);}}EndPaint(h,&ps);}
bool trackExit(HWND h){
 TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};
 return TrackMouseEvent(&t)!=FALSE;
}
LRESULT CALLBACK canvasProc(HWND h,UINT m,WPARAM w,LPARAM l){
 switch(m){
 case WM_ERASEBKGND:return 1;
 case WM_PAINT:drawCanvas(h);return 0;
 case WM_LBUTTONDOWN:{
  if(closing||GetForegroundWindow()!=ui)return 0;
  auto route=pen.down(gate.p);
  if(route==Press::reclaim){
   back(L"Recuperaste el turno. Esta pulsación no pinta.");
   pen.interrupt(trackExit(h));return 0;
  }
  if(route==Press::swallow)return 0;
  const auto p=at(h,l);
  if(!on(p)||!trackExit(h)){pen.reset();return 0;}
  forgetApproval();prev=p;doc.human(p,p);redraw();controls();return 0;
 }
 case WM_MOUSEMOVE:{
  const bool held=(w&MK_LBUTTON)!=0;
  if(gate.p!=Phase::human){
   const auto current=messageMotion(h,l);
   const bool anyButton=(w&(MK_LBUTTON|MK_RBUTTON|MK_MBUTTON|MK_XBUTTON1|MK_XBUTTON2))!=0;
   // A duplicate stationary move message is not a human movement.
   if(!motionReclaims(lastMotion,current,anyButton))return 0;
   back(L"Movimiento, pulsación o referencia incierta del lienzo. Ya podés dibujar con una nueva pulsación.");
   pen.interrupt(held&&trackExit(h));return 0;
  }
  if(closing||GetForegroundWindow()!=ui){pen.reset();return 0;}
  if(pen.move(held)){
   auto p=at(h,l);if(!on(p)){pen.reset();return 0;}
   doc.human(prev,p);prev=p;redraw();
  }
  return 0;
 }
 case WM_LBUTTONUP:case WM_MOUSELEAVE:case WM_CANCELMODE:case WM_CAPTURECHANGED:
  pen.reset();return 0;
 case WM_RBUTTONDOWN:case WM_MBUTTONDOWN:case WM_XBUTTONDOWN:
  pen.reset();if(gate.p!=Phase::human)back(L"Recuperaste el turno.");return m==WM_XBUTTONDOWN?TRUE:0;
 }
 return DefWindowProcW(h,m,w,l);
}

HWND ctl(HWND h,wchar_t const* cls,wchar_t const* txt,DWORD style,int x,int y,int w,int hh,int id=0){auto c=CreateWindowExW(0,cls,txt,WS_CHILD|WS_VISIBLE|style,x,y,w,hh,h,HMENU(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);if(c)SendMessageW(c,WM_SETFONT,WPARAM(GetStockObject(DEFAULT_GUI_FONT)),TRUE);return c;}
bool revokeWindowEvent(UINT m,WPARAM w){
 return (m==WM_ACTIVATE&&LOWORD(w)==WA_INACTIVE)||(m==WM_SIZE&&w==SIZE_MINIMIZED)||
  m==WM_CANCELMODE||m==WM_ENTERMENULOOP||m==WM_ENTERSIZEMOVE;
}
wchar_t const* revokeWindowReason(UINT m){
 switch(m){
 case WM_ACTIVATE:return L"La ventana perdió el foco. Turno devuelto.";
 case WM_SIZE:return L"Se minimizó la ventana. Turno humano.";
 case WM_ENTERMENULOOP:return L"Menú abierto. Turno humano.";
 case WM_ENTERSIZEMOVE:return L"Inicio de movimiento o tamaño de ventana. Turno humano.";
 default:return L"Windows canceló la interacción. Turno humano.";
 }
}
bool localEscape(UINT m,WPARAM key,bool ownOrThread,bool foreground){
 return (m==WM_KEYDOWN||m==WM_SYSKEYDOWN)&&key==VK_ESCAPE&&ownOrThread&&foreground;
}
LRESULT CALLBACK mainProc(HWND h,UINT m,WPARAM w,LPARAM l){
 // Revoke before a modal loop can dispatch another timer. Preserve normal Windows processing,
 // including activation and deactivation focus semantics for this own window.
 if(revokeWindowEvent(m,w)){revoke(revokeWindowReason(m));return DefWindowProcW(h,m,w,l);}
 if(localEscape(m,w,h==ui,GetForegroundWindow()==h)){revoke(L"Recuperaste el turno con Esc.");return 0;}
 switch(m){case WM_CREATE:{ui=h;
 ctl(h,L"STATIC",L"1. Dibujá con tu mouse en negro, preferentemente a la derecha. Lienzo local 640 × 320. Se pierde al cerrar.",SS_NOPREFIX,14,9,650,21);
 canvasWin=CreateWindowExW(WS_EX_CLIENTEDGE,L"BlueSalamancaV13Canvas",L"",WS_VISIBLE|WS_CHILD,14,33,W+4,H+4,h,nullptr,GetModuleHandleW(nullptr),nullptr);
 ctl(h,L"STATIC",L"2. Elegí el pedido:",0,14,369,119,21);orderCtl=ctl(h,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,135,364,520,260,SelectOrder);
 for(auto s:orders)SendMessageW(orderCtl,CB_ADDSTRING,0,LPARAM(s));SendMessageW(orderCtl,CB_SETCURSEL,0,0);
 checkCtl=ctl(h,L"BUTTON",L"Autorizo enviar el pedido y UNA foto de mi lienzo; conservar la foto en Evidencia.",BS_AUTOCHECKBOX|WS_TABSTOP,14,400,645,28,Consent);
 askCtl=ctl(h,L"BUTTON",L"Pedir propuesta",BS_PUSHBUTTON|WS_TABSTOP,14,435,154,32,Ask);
 cedeCtl=ctl(h,L"BUTTON",L"Confirmar un trazo",BS_PUSHBUTTON|WS_TABSTOP,175,435,249,32,Cede);
 takeCtl=ctl(h,L"BUTTON",L"Recuperar turno (Esc)",BS_PUSHBUTTON|WS_TABSTOP,432,435,222,32,Take);
 offerCtl=ctl(h,L"STATIC",L"Sin propuesta pendiente. La vista previa punteada no cambia los píxeles.",SS_NOPREFIX,14,475,640,45);
 statusCtl=ctl(h,L"STATIC",L"Turno humano. Para pedir un trazo, dibujá algo primero. No se usa el mouse del sistema para la acción de Azul.",SS_NOPREFIX,14,524,640,70);
 if(!canvasWin||!orderCtl||!checkCtl||!askCtl||!cedeCtl||!takeCtl||!offerCtl||!statusCtl)return -1;controls();return 0;}
 case WM_COMMAND:{
  if(closing||GetForegroundWindow()!=h)return 0;
  HWND c=HWND(l);if(!c||!IsWindowEnabled(c))return 0;
  if(HIWORD(w)==CBN_SELCHANGE&&LOWORD(w)==SelectOrder&&c==orderCtl){forgetApproval();controls();return 0;}
  if(HIWORD(w)!=BN_CLICKED)return 0;
  if(LOWORD(w)==Consent&&c==checkCtl){
   if(checked()){approvedRevision=doc.rev;approvedOrder=selected();}
   else forgetApproval();
   controls();
  }else if(LOWORD(w)==Ask&&c==askCtl)startRequest();
  else if(LOWORD(w)==Cede&&c==cedeCtl)startStroke();
  else if(LOWORD(w)==Take&&c==takeCtl)revoke(L"Recuperaste el turno. No se aplicará otro segmento.");
  return 0;
 }
 case WM_TIMER:
  if(w==Heart){
   if(busy)received(); // Recovery if Windows couldn't enqueue DoneMsg; only consume a completed, bound ticket.
   if(!closing)heartbeat();
  }else tick(UINT_PTR(w));
  return 0;
 case DoneMsg:received();return 0;
 case AcceptedMsg:heartbeat();return 0;
 case WM_CLOSE:
  closing=true;shutting=true;revoke(L"Cerrando.");
  if(busy){ShowWindow(h,SW_HIDE);return 0;}
  DestroyWindow(h);return 0;
 case WM_DESTROY:shutting=true;haltTimer();KillTimer(h,Heart);PostQuitMessage(0);return 0;
 }
 return DefWindowProcW(h,m,w,l);
}
bool pngRoundTrip(Canvas const& src){auto hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);if(FAILED(hr))return false;bool ok=false;
 try{auto encoded=png(reinterpret_cast<BYTE const*>(src.px.data()),W,H);auto fac=create_instance<IWICImagingFactory>(CLSID_WICImagingFactory);com_ptr<IWICStream> stream;check_hresult(fac->CreateStream(stream.put()));check_hresult(stream->InitializeFromMemory(encoded.data(),DWORD(encoded.size())));com_ptr<IWICBitmapDecoder> decoder;check_hresult(fac->CreateDecoderFromStream(stream.get(),nullptr,WICDecodeMetadataCacheOnLoad,decoder.put()));com_ptr<IWICBitmapFrameDecode> fr;check_hresult(decoder->GetFrame(0,fr.put()));UINT width{},height{};check_hresult(fr->GetSize(&width,&height));if(width==W&&height==H){com_ptr<IWICFormatConverter> cv;check_hresult(fac->CreateFormatConverter(cv.put()));check_hresult(cv->Initialize(fr.get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));Pixels row(N);check_hresult(cv->CopyPixels(nullptr,W*4,DWORD(row.size()*4),reinterpret_cast<BYTE*>(row.data())));ok=true;for(size_t i=0;i<row.size();++i)if((row[i]&0xffffff)!=(src.px[i]&0xffffff)){ok=false;break;}}}catch(...){ok=false;}CoUninitialize();return ok;}
int tests(){unsigned total=0,fail=0;auto output=[](std::string const& line){DWORD n{};WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),line.data(),DWORD(line.size()),&n,nullptr);};auto test=[&](bool yes,char const* s){++total;if(!yes)++fail;output(std::string(yes?"PASS ":"FAIL ")+s+"\r\n");};
 const auto n=std::string(32,'a'),n2=std::string(32,'c'),id=std::string("123abc"),cwd=std::string("D:\\Lab\\BridgeLab");const std::wstring cmd=orders[0];auto spec=intent(cmd);Line validLine{100,130,350,300,Ink::blue};
 auto make=[&](std::string const& data){return schema("BS12|"+n+"|"+data,n,cmd);};
 test(make("draw_line|100,130,350,300,blue").rec==Rec::line,"single_expected_blue_line");test(make("draw_line|100,130,350,300,red").rec==Rec::invalid,"wrong_color");test(make("draw_line|560,130,920,300,blue").rec==Rec::invalid,"wrong_side");
 test(make("draw_line|1001,130,350,300,blue").rec==Rec::invalid&&make("draw_line|-1,130,350,300,blue").rec==Rec::invalid,"range");
 test(make("draw_line|010,130,350,300,blue").rec==Rec::invalid&&make("draw_line|1.0,130,350,300,blue").rec==Rec::invalid,"strict_ascii_integers");
 test(make("draw_line|100,130,100,130,blue").rec==Rec::invalid,"degenerate");test(make("draw_line|100,130,101,131,blue").rec==Rec::invalid,"too_short");
 test(make("draw_line|100,130,350,300,blue\nclose").rec==Rec::invalid&&make("draw_line|100,130,350,300,blue,red").rec==Rec::invalid,"no_second_action_or_trailer");
 test(make("clarify|-").rec==Rec::clarify&&make("deny|-").rec==Rec::deny,"safe_terminal_results");test(schema("BS12|"+n2+"|draw_line|100,130,350,300,blue",n,cmd).rec==Rec::invalid,"nonce_foreign");
 test(intent(L"open anything").ink==Ink::none&&::canvasArgs(Operation::delegate,n,L"open anything","").empty(),"finite_human_orders");test(intent(orders[7]).zone==Zone::center&&intent(orders[7]).ink==Ink::green,"center_green_intent");
 auto args=::canvasArgs(Operation::delegate,n,cmd,"");test(!args.empty()&&args.back().find(imageRelative(n))!=std::wstring::npos&&args.back().find(L"BS12|")!=std::wstring::npos,"only_named_png_prompt");
 auto wait=::canvasArgs(Operation::wait,n,cmd,id);test(wait.size()==8&&wait[6]==L"180"&&wait[7]==wide(id),"one_exact_wait");test(::canvasArgs(Operation::wait,n,cmd,"*").empty(),"no_unspecified_wait");
 std::string report="== Task "+id+" done in 3 s ("+cwd+")\nAzul's answer:\nBS12|"+n+"|draw_line|100,130,350,300,blue\n\n";
 test(::canvasWait(report,id,n,cwd,cmd).c.rec==Rec::line,"exact_actual_receipt_format");test(::canvasWait(report,"456abc",n,cwd,cmd).why==Why::wrongID,"reject_wrong_completed_job");
 test(::canvasWait(report,id,n,"wrong",cmd).why==Why::cwd,"reject_foreign_cwd");test(::canvasWait(report,id,n2,cwd,cmd).why==Why::nonce,"reject_wrong_report_nonce");
 test(::canvasWait(report+"x",id,n,cwd,cmd).why!=Why::ok&&::canvasWait(report,id,n,cwd,cmd,1).why==Why::cliExit,"trailing_or_failed_receipt");
 test(acceptedID("Started task "+id+" on Azul in "+cwd+".\nWait for it with: wait\n",cwd)==id,"bind_delegate_receipt_from_cli");
 Canvas c;test(c.px.size()==N&&std::all_of(c.px.begin(),c.px.end(),[](auto x){return x==white;}),"blank_owned_pixels");
 test(c.human({490,90},{550,140})&&c.humanPixels>0&&c.rev==2,"real_local_human_raster");auto before=c.px;auto rev=c.rev;Plan p;
 test(prepare(c,validLine,spec,p)==Prep::ok&&c.px==before&&c.rev==rev,"preview_never_mutates_pixels");test(exact(c,p,0),"baseline_exact");test(step(c,p,12)&&p.done==12&&exact(c,p,12),"one_partial_segment_verified");
 auto interrupted=c.px;test(p.done<p.cells.size()&&exact(c,p,p.done),"interrupted_prefix_verified");
 test(c.px==interrupted&&c.px[90*W+490]==black,"interruption_preserves_human_and_no_extra_pixels");
 auto tamper=c;c.px[(H-1)*W+W-1]=0;test(!exact(c,p,p.done)&&!step(c,p,12),"unrelated_pixel_change_detected");c=tamper;
 auto blackbefore=c;c.px[90*W+490]=white;test(!exact(c,p,p.done),"lost_human_stroke_detected");c=blackbefore;
 while(p.done<p.cells.size()&&step(c,p,15)){}
 test(p.done==p.cells.size()&&exact(c,p,p.done)&&c.px[norm(100,130).y*W+norm(100,130).x]==rgb(Ink::blue),"full_exact_stroke");
 size_t diffs=0;for(int i=0;i<N;++i){if(before[i]!=c.px[i])++diffs;}test(diffs==p.cells.size()&&c.px[90*W+490]==black,"all_pixels_compared");
 Plan rejected;test(prepare(c,validLine,spec,rejected)==Prep::noEffect,"already_drawn_is_not_a_success");
 Canvas blocked;auto a=norm(100,130);blocked.human(a,a);test(prepare(blocked,validLine,spec,rejected)==Prep::overlap&&blocked.px[a.y*W+a.x]==black,"crossing_human_ink_rejected");
 Canvas swapped;Plan old;prepare(swapped,validLine,spec,old);swapped.human({490,90},{491,90});test(!step(swapped,old,12),"stale_revision_no_segments");
 Gate g;test(!canAsk(g,false,true,true,false)&&!canAsk(g,true,false,true,false)&&!canAsk(g,true,true,false,false)&&!canAsk(g,true,true,true,true),"per_request_checkbox_click_human_ink_exclusive");
 test(canAsk(g,true,true,true,false),"consented_one_shot");g.gen=12;g.stamp=5;g.expiry=400;g.id=id;g.nonce=n;g.p=Phase::preview;
 test(bound(g,12,n,id,5,399)&&!bound(g,13,n,id,5,399)&&!bound(g,12,n2,id,5,399)&&!bound(g,12,n,"000000",5,399)&&!bound(g,12,n,id,6,399),"generation_id_nonce_revision");
 test(!bound(g,12,n,id,5,400)&&!allowConfirm(g,false,true,true)&&!allowConfirm(g,true,false,true),"expiry_and_explicit_focused_confirmation");
 test(claim(g,true,true,true)&&!claim(g,true,true,true),"one_claim_no_duplicate");g.p=Phase::human;++g.gen;test(!bound(g,12,n,id,5,1)&&!claim(g,true,true,true),"stale_after_takeback_no_resume");
 {bool ok=true;for(auto z:{Pt{2,0},Pt{0,3},Pt{3,2},Pt{9,6},Pt{8,4},Pt{3,8},Pt{11,15},Pt{-9,6},Pt{8,-4},Pt{-11,-15}}){for(int dir:{-1,1}){Pt a0{20,20},b0{20+dir*z.x,20+dir*z.y};std::vector<uint8_t> got(N);raster(a0,b0,[&](int i){got[i]=1;});ok=ok&&(got==reference(a0,b0));}}test(ok,"independent_interpolation_oracle_octants_and_ties");}
 {Canvas z;Plan safe;prepare(z,validLine,spec,safe);safe.cells[0]=N-1;auto b0=z.px;test(!step(z,safe,1)&&z.px==b0,"outside_oracle_refused_before_any_pixel");
  prepare(z,validLine,spec,safe);safe.cells.pop_back();step(z,safe,safe.cells.size());test(!exact(z,safe,safe.cells.size()),"full_verification_detects_missing_expected_pixel");}
 test(turnLive(true,true,true,false,8,9)&&!turnLive(false,true,true,false,8,9)&&!turnLive(true,false,true,false,8,9)&&!turnLive(true,true,false,false,8,9)&&!turnLive(true,true,true,true,8,9)&&!turnLive(true,true,true,false,9,9),"blur_revoke_revision_close_expiry_stop_next_segment");
 {
  Gesture gesture;bool reclaimed=true;
  for(auto phase0:{Phase::draw,Phase::preview,Phase::wait}){
   gesture.reset();reclaimed&=gesture.down(phase0)==Press::reclaim&&!gesture.move(true)&&gesture.down(Phase::human)==Press::swallow;
  }
  test(reclaimed,"first_press_reclaims_without_a_mark");
  gesture.interrupt(false);
  test(!gesture.move(false)&&!gesture.move(true)&&gesture.down(Phase::human)==Press::ink&&gesture.move(true),
       "pointer_takeback_allows_first_independent_human_press");
  gesture.interrupt(true);
  test(!gesture.move(true)&&!gesture.move(false)&&gesture.down(Phase::human)==Press::ink,
       "release_without_up_resets_consumed_gesture");
  gesture.reset();
  test(!gesture.move(true)&&gesture.down(Phase::human)==Press::ink,"leave_while_pressed_has_no_stuck_button_or_reentry_line");
  test(currentImage(true,5,0,5,0)&&!currentImage(false,5,0,5,0)&&!currentImage(true,5,0,6,0)&&
       !currentImage(true,5,0,5,1)&&!currentImage(true,5,-1,5,-1),"consent_bound_to_order_and_image_revision");
 }
 {
  Gate g0;g0.gen=3;g0.stamp=4;g0.p=Phase::wait;g0.nonce=n;g0.id=id;g0.expiry=100;
  Receipt rec{n,id,3,4};Answer r;r.gen=3;r.rev=4;r.id=id;r.dispatchId=id;r.n=n;
  auto live=[&](){return taskBound(g0,rec,r,4,99,false,true);};
  test(!sameWorker(rec,r,false)&&live(),"ignore_completion_message_before_worker_finishes");
  test(!taskBound(g0,rec,r,4,99,true,true)&&!taskBound(g0,rec,r,4,99,false,false),"close_or_inactive_discards_late_receipt");
  test(!taskBound(g0,rec,r,4,100,false,true)&&!taskBound(g0,rec,r,5,99,false,true),"expired_or_edited_canvas_no_preview");
  r.dispatchId="456def"; test(!sameWorker(rec,r,true),"other_worker_id_cannot_clear_busy");r.dispatchId=id;
  r.id="456def";test(!live(),"wrong_result_id_no_preview");r.id=id;
  r.rev=3;test(!live(),"wrong_worker_image_revision_no_preview");r.rev=4;
  r.problem=L"timeout";test(!live(),"timeout_after_acceptance_no_preview");r.problem.clear();
  auto noId=rec;noId.id.clear();auto failed=r;failed.id.clear();failed.dispatchId.clear();failed.problem=L"no delegate";
  test(sameWorker(noId,failed,true)&&!taskBound(g0,noId,failed,4,99,false,true),"local_failure_can_drain_but_cannot_offer");
  Plan gone;returnTurn(g0,blocked,gone);
  test(!live()&&g0.p==Phase::human&&g0.spent&&g0.id.empty()&&g0.nonce.empty(),"revoked_while_waiting_late_result_is_terminal");
  g0.p=Phase::wait;g0.stamp=4;g0.nonce=n;g0.id=id;g0.expiry=101;g0.spent=false;
  test(!live(),"reopened_window_generation_refuses_old_reply_even_same_id");
 }
 {
  Canvas paper;paper.human({490,90},{550,140});
  Plan interruptedPlan;Gate turn;turn.p=Phase::draw;
  bool ready=prepare(paper,validLine,spec,interruptedPlan)==Prep::ok&&step(paper,interruptedPlan,195);
  const auto partial=paper.px;
  bool verified=returnTurn(turn,paper,interruptedPlan);
  test(ready&&verified&&turn.p==Phase::human&&interruptedPlan.cells.empty()&&!step(paper,interruptedPlan,1)&&paper.px==partial&&paper.px[90*W+490]==black,
       "partial_verified_and_pending_segments_destroyed_on_takeback");
  test(!liveTimer(551,550,Phase::draw)&&!liveTimer(550,550,turn.p)&&!liveTimer(0,0,Phase::draw)&&liveTimer(551,551,Phase::draw),
       "stale_queued_timer_cannot_resume_or_advance_a_different_line");
  Canvas altered;Gate drawGate;drawGate.p=Phase::draw;Plan bad;
  prepare(altered,validLine,spec,bad);step(altered,bad,2);altered.px.back()=black;
  test(!returnTurn(drawGate,altered,bad)&&bad.cells.empty()&&drawGate.p==Phase::human,"unverified_partial_reported_without_retry");
 }
 {
  // The fake clock is sampled at claim time, after earlier bitmap validation.
  Gate old;old.p=Phase::preview;old.expiry=100;uint64_t deadline=0;
  test(!claimTimed(old,true,true,true,10000,[](){return uint64_t(100);},deadline)&&deadline==0&&old.p==Phase::preview,
       "C133_01_equal_or_late_preview_never_claims");
  test(!claimTimed(old,true,true,true,4598,[](){return uint64_t(99);},deadline)&&deadline==0&&old.p==Phase::preview,
       "C133_02_insufficient_total_budget_no_claim");
  test(claimTimed(old,true,true,true,4599,[](){return uint64_t(99);},deadline)&&deadline==4599&&deadline>old.expiry&&old.p==Phase::draw,
       "C133_03_valid_consent_separate_action_budget_within_total");
  uint64_t duplicateDeadline{};
  test(!claimTimed(old,true,true,true,4599,[](){return uint64_t(99);},duplicateDeadline)&&duplicateDeadline==0,
       "C133_04_single_claim_even_with_remaining_budget");
  test(actionDeadline(12,12)==0&&actionDeadline(11,12)==0&&actionDeadline(UINT64_MAX,UINT64_MAX-DrawBudget)==UINT64_MAX,
       "C133_05_deadline_saturating_without_overflow");
  Canvas paper;paper.human({490,90},{550,140});Plan pendingLine;prepare(paper,validLine,spec,pendingLine);const auto unchanged=paper.px;
  unsigned checks=0;
  const bool attempted=stepGuarded(paper,pendingLine,4,[&](){++checks;return turnLive(true,true,true,false,100,100);});
  test(!attempted&&checks==1&&pendingLine.done==0&&paper.px==unchanged,
       "C133_06_recheck_after_bitmap_validation_before_any_commit");
  bool admitted=stepGuarded(paper,pendingLine,4,[](){return turnLive(true,true,true,false,99,100);});const auto partial=paper.px;
  test(admitted&&exact(paper,pendingLine,4)&&!stepGuarded(paper,pendingLine,4,[](){return turnLive(true,true,true,false,100,100);})&&paper.px==partial,
       "C133_07_admitted_prefix_verified_late_next_tick_no_change");
 }
 {
  test(!revokeWindowEvent(WM_ACTIVATE,WA_ACTIVE)&&!revokeWindowEvent(WM_ACTIVATE,WA_CLICKACTIVE)&&
       revokeWindowEvent(WM_ACTIVATE,WA_INACTIVE)&&!revokeWindowEvent(WM_SIZE,SIZE_RESTORED)&&revokeWindowEvent(WM_SIZE,SIZE_MINIMIZED),
       "C133_08_activation_and_minimize_only_revoke_on_loss");
  bool safe=true;
  for(auto event:{WM_ENTERMENULOOP,WM_ENTERSIZEMOVE,WM_CANCELMODE})for(auto phase0:{Phase::wait,Phase::preview,Phase::draw}){
   Canvas paper;paper.human({490,90},{550,140});Plan p0;prepare(paper,validLine,spec,p0);
   if(phase0==Phase::draw)step(paper,p0,3);
   const auto snapshot=paper.px;Gate g1;g1.p=phase0;g1.gen=47;
   safe&=revokeWindowEvent(event,0);
   if(revokeWindowEvent(event,0))safe&=returnTurn(g1,paper,p0);
   if(liveTimer(17,17,g1.p))step(paper,p0,3);
   safe&=g1.p==Phase::human&&g1.gen==48&&g1.spent&&paper.px==snapshot&&p0.cells.empty();
  }
  test(safe,"C133_09_modal_entry_or_cancel_no_more_queued_segments_all_phases");
  test(localEscape(WM_KEYDOWN,VK_ESCAPE,true,true)&&localEscape(WM_SYSKEYDOWN,VK_ESCAPE,true,true)&&
       !localEscape(WM_SYSKEYDOWN,VK_ESCAPE,true,false)&&!localEscape(WM_KEYDOWN,VK_ESCAPE,false,true)&&
       !localEscape(WM_KEYUP,VK_ESCAPE,true,true)&&!localEscape(WM_KEYDOWN,VK_RETURN,true,true),
       "C133_10_escape_own_or_thread_keyboard_foreground_only");
  test(!motionReclaims({-192,50,true},{-192,50,true},false)&&motionReclaims({-192,50,true},{-191,50,true},false)&&
       motionReclaims({-192,50,true},{-192,50,true},true)&&motionReclaims({}, {0,0,true},false)&&motionReclaims({0,0,true},{},false),
       "C133_11_stationary_duplicate_not_motion_actual_change_or_button_or_unknown_revokes");
  bool safeMotion=true;
  for(auto phase0:{Phase::wait,Phase::preview,Phase::draw}){
   Canvas paper;paper.human({490,90},{550,140});Plan p0;prepare(paper,validLine,spec,p0);
   if(phase0==Phase::draw)step(paper,p0,3);auto snapshot=paper.px;
   Gate g1;g1.p=phase0;g1.gen=49;MotionPoint baseline{200,111,true};
   if(motionReclaims(baseline,baseline,false))returnTurn(g1,paper,p0);
   safeMotion&=g1.p==phase0&&g1.gen==49&&paper.px==snapshot;
   if(motionReclaims(baseline,{201,111,true},false))safeMotion&=returnTurn(g1,paper,p0);
   if(liveTimer(17,17,g1.p))step(paper,p0,3);
   safeMotion&=g1.p==Phase::human&&g1.gen==50&&paper.px==snapshot&&p0.cells.empty();
  }
  test(safeMotion,"C133_12_motion_takeback_preserves_prefix_stationary_keeps_turn");
  using DE=telemetry::DrawEffect;
  test(drawOutcome(true,0,10)==DE::unchanged&&drawOutcome(true,3,10)==DE::partial&&drawOutcome(true,10,10)==DE::complete&&
       drawOutcome(false,3,10)==DE::uncertain&&drawOutcome(true,11,10)==DE::uncertain&&drawOutcome(true,0,0)==DE::uncertain,
       "C133_13_exact_draw_outcome_complete_partial_unchanged_uncertain");
 }
 test(pngRoundTrip(c),"REAL_WIC_memory_PNG_encode_decode_all_204800_pixels");
 output("TOTAL "+std::to_string(total-fail)+"/"+std::to_string(total)+" PASS; real CPU raster and memory PNG; NO GUI, NO INPUT, NO BRIDGE JOB.\r\n");return fail?1:0;}
int run(HINSTANCE inst){
 WNDCLASSW c{};c.hInstance=inst;c.lpfnWndProc=mainProc;c.lpszClassName=L"BlueSalamancaV13Panel";c.hCursor=LoadCursor(nullptr,IDC_ARROW);c.hbrBackground=GetSysColorBrush(COLOR_BTNFACE);
 if(!RegisterClassW(&c))return 3;c.lpfnWndProc=canvasProc;c.lpszClassName=L"BlueSalamancaV13Canvas";c.hCursor=LoadCursor(nullptr,IDC_CROSS);if(!RegisterClassW(&c))return 3;
 DWORD style=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;RECT bounds0{0,0,674,604};AdjustWindowRect(&bounds0,style,FALSE);
 ui=CreateWindowExW(0,L"BlueSalamancaV13Panel",L"BlueSalamanca V0.13.4 · Lienzo por turnos",style,CW_USEDEFAULT,CW_USEDEFAULT,bounds0.right-bounds0.left,bounds0.bottom-bounds0.top,nullptr,nullptr,inst,nullptr);if(!ui)return 4;ShowWindow(ui,SW_SHOWNORMAL);UpdateWindow(ui);
 MSG msg{};BOOL status;
 while((status=GetMessageW(&msg,nullptr,0,0))>0){
  if(localEscape(msg.message,msg.wParam,!msg.hwnd||msg.hwnd==ui||IsChild(ui,msg.hwnd),GetForegroundWindow()==ui)){
   revoke(L"Recuperaste el turno con Esc.");continue;
  }
  if(!IsDialogMessageW(ui,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
 }
 return status<0?5:0;
}
} // namespace canvas13
