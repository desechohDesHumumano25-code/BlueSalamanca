#pragma once
#include <dwmapi.h>
#pragma comment(lib,"dwmapi.lib")
// Visible target-only annotation: one local session armed by a real panel button.
// Uses no capture, image inspection, input synthesis, Bridge or file I/O.
namespace mark9 {
constexpr wchar_t ClassName[]=L"BlueSalamanca.V0_10.MarcaEditor";
constexpr UINT_PTR Timer=96;
constexpr DWORD Span=20000, Step=100;
constexpr DWORD Style=WS_POPUP|WS_DISABLED;
constexpr DWORD Ex=WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TRANSPARENT;
constexpr UINT PositionFlags=SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_NOSENDCHANGING;
struct DpiScope {DPI_AWARENESS_CONTEXT old{};bool physical{};
 DpiScope(){old=SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  physical=old&&AreDpiAwarenessContextsEqual(GetThreadDpiAwarenessContext(),DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);}
 ~DpiScope(){if(old)SetThreadDpiAwarenessContext(old);} };
bool inside(RECT a,RECT b){return b.left<b.right&&b.top<b.bottom&&a.left<=b.left&&a.top<=b.top&&a.right>=b.right&&a.bottom>=b.bottom;}
bool crosses(RECT a,RECT b){return a.left<b.right&&a.right>b.left&&a.top<b.bottom&&a.bottom>b.top;}
bool timeOK(uint64_t begin,uint64_t now){return now>=begin&&now-begin<Span;}
bool mayDraw(bool armed,bool live,bool front,bool uncovered,bool stable,bool moving,bool revoked){
 return armed&&live&&front&&uncovered&&stable&&!moving&&!revoked;}
bool plan(RECT ed,RECT monitor,UINT dpi,RECT& glyph){
 if(dpi<48||dpi>768||!inside(monitor,ed))return false;
 const LONG edge=(std::min)(60L,(std::max)(22L,LONG(MulDiv(31,int(dpi),96))));
 const LONG inset=(std::max)(6L,edge/3);
 if(int64_t(ed.right)-ed.left<edge+2LL*inset||int64_t(ed.bottom)-ed.top<edge+2LL*inset)return false;
 glyph={ed.right-inset-edge,ed.top+inset,ed.right-inset,ed.top+inset+edge};return inside(ed,glyph);}
struct Stability{RECT last{};UINT dpi{};bool has{};
 bool tick(RECT r,UINT d){bool ok=has&&dpi==d&&EqualRect(&last,&r);last=r;dpi=d;has=true;return ok;}
 void clear(){has=false;dpi=0;last={};}};
struct Session{bool armed{},shown{},drag{};uint64_t begin{};Target id{};HWND glyph{};HWINEVENTHOOK watch[5]{};Stability stable;RECT placed{};UINT dpi{};};
Session session{};HWND startButton{},stopButton{},label{};
const DWORD events[]={EVENT_SYSTEM_MOVESIZESTART,EVENT_SYSTEM_MOVESIZEEND,EVENT_SYSTEM_MINIMIZESTART,EVENT_OBJECT_LOCATIONCHANGE,EVENT_OBJECT_DESTROY};
void enable(){if(startButton)EnableWindow(startButton,!session.armed&&phase==Phase::ready&&!remoteBusy&&!withdrawn.load()&&!closing);
 if(stopButton)EnableWindow(stopButton,session.armed);}
void message(wchar_t const* s){if(label){wchar_t buf[256]{};GetWindowTextW(label,buf,256);if(lstrcmpW(buf,s))SetWindowTextW(label,s);}}
void hide(){if(session.glyph&&session.shown){ShowWindow(session.glyph,SW_HIDE);session.shown=false;}}
void stop(wchar_t const* why=L"Marca apagada. Sin captura ni acción."){
 bool active=session.armed;session.armed=false;hide();if(panel)KillTimer(panel,Timer);
 for(auto& h:session.watch){auto h0=h;h=nullptr;if(h0)UnhookWinEvent(h0);}
 auto g=session.glyph;session.glyph=nullptr;if(g)DestroyWindow(g);session={};if(active)message(why);enable();}
bool monitorFor(RECT ed,RECT& screen){auto mon=MonitorFromRect(&ed,MONITOR_DEFAULTTONULL);MONITORINFO mi{sizeof(mi)};
 if(!mon||!GetMonitorInfoW(mon,&mi)||!inside(mi.rcMonitor,ed))return false;screen=mi.rcMonitor;return true;}
bool editorPixels(HWND edit,RECT& screen){RECT c{},outer{};if(!GetClientRect(edit,&c)||IsRectEmpty(&c)||!GetWindowRect(edit,&outer))return false;
 POINT a{c.left,c.top},b{c.right,c.bottom};if(!ClientToScreen(edit,&a)||!ClientToScreen(edit,&b))return false;
 screen={a.x,a.y,b.x,b.y};return inside(outer,screen);}
bool clearAbove(HWND root,RECT protectedBounds,HWND glyph,HWND& immediatelyAbove){
 // Only geometric occlusion. Never read another window's name, class, process, contents or pixels.
 // Inspect only predecessors in Z order above the owned root; no desktop capture or global hook.
 immediatelyAbove=nullptr;HWND w=GetWindow(root,GW_HWNDPREV);unsigned seen=0;
 for(;w;w=GetWindow(w,GW_HWNDPREV)){if(++seen>256||!IsWindow(w))return false;
  if(w==glyph)continue;if(!immediatelyAbove)immediatelyAbove=w;
  if(!IsWindowVisible(w)||IsIconic(w))continue;DWORD cloak=0;if(SUCCEEDED(DwmGetWindowAttribute(w,DWMWA_CLOAKED,&cloak,sizeof(cloak)))&&cloak)continue;RECT r{};if(!GetWindowRect(w,&r))return false;
  if(crosses(r,protectedBounds))return false;
 }
 return IsWindow(root)&&GetForegroundWindow()==root;}
LRESULT CALLBACK overlayProc(HWND h,UINT m,WPARAM w,LPARAM l){
 switch(m){case WM_NCHITTEST:return HTTRANSPARENT;case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
 case WM_ERASEBKGND:return 1;case WM_PAINT:{PAINTSTRUCT p{};auto dc=BeginPaint(h,&p);if(dc){
  RECT r{};GetClientRect(h,&r);const int n=r.right;POINT a[]={{n-2,2},{n-2,n/3},{n*3/5,n*3/5},{n*4/5,n*4/5},{2,n-3},{n/5,n/5},{n*2/5,n*2/5}};
  HPEN pen=CreatePen(PS_SOLID,2,RGB(17,61,37));HBRUSH br=CreateSolidBrush(RGB(66,245,125));
  if(pen&&br){auto op=SelectObject(dc,pen);auto ob=SelectObject(dc,br);Polygon(dc,a,7);SelectObject(dc,ob);SelectObject(dc,op);}
  if(pen)DeleteObject(pen);if(br)DeleteObject(br);}EndPaint(h,&p);return 0;}}
 return DefWindowProcW(h,m,w,l);}
bool shape(HWND glyph,int n){POINT a[]={{n-2,2},{n-2,n/3},{n*3/5,n*3/5},{n*4/5,n*4/5},{2,n-3},{n/5,n/5},{n*2/5,n*2/5}};
 auto r=CreatePolygonRgn(a,7,WINDING);if(!r)return false;if(!SetWindowRgn(glyph,r,FALSE)){DeleteObject(r);return false;}return true;}
bool installClass(){WNDCLASSW wc{};wc.hInstance=instance;wc.lpszClassName=ClassName;wc.lpfnWndProc=overlayProc;return RegisterClassW(&wc)!=0;}
bool isOrdinary(HWND h){if(!h||!IsWindow(h))return false;auto ex=GetWindowLongPtrW(h,GWL_EXSTYLE);auto st=GetWindowLongPtrW(h,GWL_STYLE);
 return !(ex&WS_EX_TOPMOST)&&(ex&Ex)==Ex&&(st&WS_DISABLED)&&(st&WS_POPUP);}
bool show(RECT box,RECT ed,UINT dpi,HWND predecessor){
 auto& s=session;const auto n=box.right-box.left;
 if(!s.glyph){s.glyph=CreateWindowExW(Ex,ClassName,L"",Style,box.left,box.top,n,n,nullptr,nullptr,instance,nullptr);
  if(!isOrdinary(s.glyph)||!AreDpiAwarenessContextsEqual(GetWindowDpiAwarenessContext(s.glyph),DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)||
    !SetLayeredWindowAttributes(s.glyph,0,245,LWA_ALPHA))return false;}
 if(!isOrdinary(s.glyph))return false;
 if(s.shown&&!EqualRect(&s.placed,&box))hide();
 if(!s.shown){if(!shape(s.glyph,n))return false;
  // Remain in the ordinary band. Never pass HWND_TOPMOST or a topmost window as insertion point.
  HWND after=predecessor&&!(GetWindowLongPtrW(predecessor,GWL_EXSTYLE)&WS_EX_TOPMOST)?predecessor:HWND_TOP;
  if(GetForegroundWindow()!=s.id.root||!SetWindowPos(s.glyph,after,box.left,box.top,n,n,PositionFlags))return false;
  if(GetForegroundWindow()!=s.id.root||!isOrdinary(s.glyph))return false;
  // Revalidate editor, z position and rectangle before making any pixels visible.
  HWND pre{};RECT ed2{},physical{};if(!editorPixels(s.id.edit,ed2)||!EqualRect(&ed2,&ed)||!clearAbove(s.id.root,ed,s.glyph,pre)||
   GetWindow(s.id.root,GW_HWNDPREV)!=s.glyph||!GetWindowRect(s.glyph,&physical)||!EqualRect(&physical,&box))return false;
  if(!timeOK(s.begin,GetTickCount64())||!SetWindowPos(s.glyph,nullptr,0,0,0,0,PositionFlags|SWP_NOZORDER|SWP_NOMOVE|SWP_NOSIZE|SWP_SHOWWINDOW))return false;
  s.shown=true;s.placed=box;s.dpi=dpi;InvalidateRect(s.glyph,nullptr,FALSE);}
 HWND pre{};RECT now{},at{};return timeOK(s.begin,GetTickCount64())&&GetForegroundWindow()==s.id.root&&isOrdinary(s.glyph)&&editorPixels(s.id.edit,now)&&EqualRect(&ed,&now)&&GetWindowRect(s.glyph,&at)&&
  EqualRect(&at,&box)&&GetWindow(s.id.root,GW_HWNDPREV)==s.glyph&&clearAbove(s.id.root,ed,s.glyph,pre);}
void CALLBACK scopedGeometry(HWINEVENTHOOK hook,DWORD ev,HWND h,LONG obj,LONG child,DWORD tid,DWORD){
 auto& s=session;if(!s.armed||tid!=s.id.tid||(h!=s.id.root&&h!=s.id.edit))return;
 bool oursHook=false;for(auto hk:s.watch)if(hk&&hk==hook)oursHook=true;if(!oursHook)return;
 if(ev==EVENT_SYSTEM_MOVESIZESTART||ev==EVENT_SYSTEM_MOVESIZEEND||ev==EVENT_SYSTEM_MINIMIZESTART){if(h!=s.id.root)return;if(ev==EVENT_SYSTEM_MOVESIZESTART)s.drag=true;else if(ev==EVENT_SYSTEM_MOVESIZEEND)s.drag=false;}
 else if(child!=CHILDID_SELF||(obj!=OBJID_WINDOW&&obj!=OBJID_CLIENT))return;
 hide();s.stable.clear();if(ev==EVENT_OBJECT_DESTROY){stop(L"El destino se cerró. Marca apagada.");}}
void tick(){auto& s=session;if(!s.armed)return;
 if(!timeOK(s.begin,GetTickCount64())||withdrawn.load()||closing||phase!=Phase::ready||remoteBusy){stop(L"Marca finalizada. Sin captura ni acción.");return;}
 if(!alive()||!owned.bound||s.id.root!=owned.root||s.id.edit!=owned.edit||!ours(s.id.root)||!ours(s.id.edit)){stop(L"El Bloc original ya no está. Marca apagada.");return;}
 auto pause=[&](wchar_t const* why){hide();s.stable.clear();message(why);};
 if(s.drag||GetForegroundWindow()!=s.id.root||!structure(s.id.root,s.id.edit)||!captionOK(s.id.root,true)){
  pause(L"En pausa: poné al frente el Bloc original, visible y quieto.");return;}
 DpiScope ctx;if(!ctx.physical){stop(L"Sin coordenadas físicas fiables. No se dibujó la marca.");return;}
 Target t{};if(!target(t)||!identity(s.id,t)){pause(L"Sin identidad o geometría verificable; marca oculta.");return;}
 RECT ed{},monitor{},box{};UINT dpi=GetDpiForWindow(t.edit);HWND prev{};
 if(!editorPixels(t.edit,ed)||!inside(t.rr,ed)||!monitorFor(ed,monitor)||!plan(ed,monitor,dpi,box)||!clearAbove(t.root,ed,s.glyph,prev)){
  pause(L"Zona tapada, fuera de un monitor o incierta: marca oculta.");return;}
 bool stable=s.stable.tick(ed,dpi);if(!mayDraw(s.armed,true,true,true,stable,s.drag,withdrawn.load())){hide();message(L"Esperando dos muestras estables del editor.");return;}
 if(!show(box,ed,dpi,prev)){pause(L"Superposición o posición incierta: marca oculta.");return;}
 message(L"Flecha verde: editor del Bloc. Se oculta al mover o tapar.");}
void start(){if(session.armed||phase!=Phase::ready||remoteBusy||closing||withdrawn.load()||GetForegroundWindow()!=panel)return;
 DpiScope ctx;Target t{};if(!ctx.physical||!target(t)){message(L"No se pudo identificar el editor del Bloc de prueba.");return;}
 session.id=t;session.armed=true;session.begin=GetTickCount64();
 for(unsigned i=0;i<5;++i){session.watch[i]=SetWinEventHook(events[i],events[i],nullptr,scopedGeometry,t.pid,t.tid,WINEVENT_OUTOFCONTEXT);
  if(!session.watch[i]){stop(L"No se pudo vigilar sólo este Bloc. Marca apagada.");return;}}
 if(!SetTimer(panel,Timer,Step,nullptr)){stop(L"Sin temporizador acotado. Marca apagada.");return;}
 enable();message(L"Armada por 20 s. Hacé clic vos en el Bloc para verla.");}
} // namespace mark9
