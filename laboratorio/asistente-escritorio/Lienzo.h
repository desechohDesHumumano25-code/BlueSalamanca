#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>
namespace paint12 {
constexpr int W=640,H=320,N=W*H;constexpr uint32_t white=0x00ffffff,black=0x00000000;
enum class Ink{none,blue,red,green};enum class Zone{left,center,right};
struct Intent{Ink ink=Ink::none;Zone zone=Zone::left;};
constexpr std::array<wchar_t const*,9> orders={L"Dibujá una línea azul a la izquierda",L"Dibujá una línea azul en el centro",L"Dibujá una línea azul a la derecha",
 L"Dibujá una línea roja a la izquierda",L"Dibujá una línea roja en el centro",L"Dibujá una línea roja a la derecha",
 L"Dibujá una línea verde a la izquierda",L"Dibujá una línea verde en el centro",L"Dibujá una línea verde a la derecha"};
Intent intent(std::wstring_view order){for(size_t i=0;i<orders.size();++i)if(order==orders[i])return{Ink(1+i/3),Zone(i%3)};return{};}
uint32_t rgb(Ink i){switch(i){case Ink::blue:return 0x002765E1;case Ink::red:return 0x00C93228;case Ink::green:return 0x00148745;default:return white;}}
wchar_t const* colorName(Ink i){return i==Ink::blue?L"azul":i==Ink::red?L"roja":i==Ink::green?L"verde":L"?";}
struct Line{int x{},y{},u{},v{};Ink ink=Ink::none;};enum class Rec{invalid,line,clarify,deny};
struct Choice{Rec rec=Rec::invalid;Line line{};};
bool hexNonce(std::string_view s){return s.size()==32&&std::all_of(s.begin(),s.end(),[](char c){return(c>='0'&&c<='9')||(c>='a'&&c<='f');});}
bool number(std::string_view s,int& out){if(s.empty()||s.size()>4||(s.size()>1&&s.front()=='0'))return false;int v=0;for(auto c:s){if(c<'0'||c>'9')return false;v=v*10+c-'0';}if(v>1000)return false;out=v;return true;}
bool inZone(int x,Zone z){return z==Zone::left?x>=0&&x<=440:z==Zone::right?x>=560&&x<=1000:x>=325&&x<=675;}
bool valid(Line l,Intent i){if(i.ink==Ink::none||l.ink!=i.ink||!inZone(l.x,i.zone)||!inZone(l.u,i.zone)||l.y<0||l.v<0||l.y>1000||l.v>1000)return false;
 const int x=l.u-l.x,y=l.v-l.y;return (x*x+y*y)>=2500;}
Choice schema(std::string_view s,std::string const& n,std::wstring_view request){
 if(!hexNonce(n)||intent(request).ink==Ink::none||s.size()>110)return{};const auto prefix="BS12|"+n+"|";if(!s.starts_with(prefix))return{};s.remove_prefix(prefix.size());if(s=="deny|-")return{Rec::deny,{}};if(s=="clarify|-")return{Rec::clarify,{}};
 if(!s.starts_with("draw_line|"))return{};s.remove_prefix(10);Line l;int* fields[]={&l.x,&l.y,&l.u,&l.v};for(auto p:fields){auto pos=s.find(',');if(pos==s.npos||!number(s.substr(0,pos),*p))return{};s.remove_prefix(pos+1);}
 l.ink=s=="blue"?Ink::blue:s=="red"?Ink::red:s=="green"?Ink::green:Ink::none;return valid(l,intent(request))?Choice{Rec::line,l}:Choice{};}
struct Pt{int x{},y{};};bool on(Pt p){return p.x>=0&&p.x<W&&p.y>=0&&p.y<H;}
Pt norm(int x,int y){return{(x*(W-1)+500)/1000,(y*(H-1)+500)/1000};}
template<class Fn>void raster(Pt a,Pt b,Fn pixel){if(!on(a)||!on(b))return;int dx=abs(b.x-a.x),sx=a.x<b.x?1:-1,dy=-abs(b.y-a.y),sy=a.y<b.y?1:-1,e=dx+dy;
 for(;;){for(auto k:{Pt{0,0},Pt{-1,0},Pt{1,0},Pt{0,-1},Pt{0,1}}){auto p=Pt{a.x+k.x,a.y+k.y};if(on(p))pixel(p.y*W+p.x);}if(a.x==b.x&&a.y==b.y)break;const int e2=e*2;if(e2>=dy){e+=dy;a.x+=sx;}if(e2<=dx){e+=dx;a.y+=sy;}}}
using Pixels=std::vector<uint32_t>;
// Independent bitmap oracle: dominant-axis integer interpolation, not the segment writer's Bresenham state.
std::vector<uint8_t> reference(Pt a,Pt b){std::vector<uint8_t> allowed(N);if(!on(a)||!on(b))return allowed;const int dx=abs(b.x-a.x),dy=abs(b.y-a.y),xs=a.x<=b.x?1:-1,ys=a.y<=b.y?1:-1,den=(std::max)(dx,dy);
 for(int t=0;t<=den;++t){const int x=a.x+xs*(den?(t*dx+den/2)/den:0),y=a.y+ys*(den?(t*dy+den/2)/den:0);
 for(int cy=(std::max)(0,y-1);cy<=(std::min)(H-1,y+1);++cy)for(int cx=(std::max)(0,x-1);cx<=(std::min)(W-1,x+1);++cx)
 if(abs(cx-x)+abs(cy-y)<=1)allowed[cy*W+cx]=1;}return allowed;}
struct Canvas{Pixels px=Pixels(N,white);uint64_t rev=1,humanPixels{};bool human(Pt a,Pt b){bool changed=false;raster(a,b,[&](int p){if(px[p]!=black){px[p]=black;++humanPixels;changed=true;}});if(changed)++rev;return changed;}};
struct Plan{Pixels before;std::vector<uint8_t> oracle;std::vector<int> cells;Line line;uint64_t rev{};size_t done{};};
enum class Prep{ok,invalid,overlap,noEffect};
Prep prepare(Canvas const& c,Line l,Intent i,Plan& dest){dest={};if(!valid(l,i)||c.px.size()!=N)return Prep::invalid;
 std::vector<uint8_t> mark(N);std::vector<int> cells;bool other=false,allSame=true;
 raster(norm(l.x,l.y),norm(l.u,l.v),[&](int p){if(mark[p])return;mark[p]=1;cells.push_back(p);allSame&=c.px[p]==rgb(l.ink);other|=c.px[p]!=white;});
 auto oracle=reference(norm(l.x,l.y),norm(l.u,l.v));if(cells.empty()||oracle!=mark)return Prep::invalid;if(allSame)return Prep::noEffect;if(other)return Prep::overlap;dest.oracle=std::move(oracle);dest.before=c.px;dest.line=l;dest.cells=std::move(cells);dest.rev=c.rev;return Prep::ok;}
bool exact(Canvas const& c,Plan const& p,size_t completed){if(c.px.size()!=N||p.before.size()!=N||p.oracle.size()!=N||completed>p.cells.size()||p.cells.empty())return false;
 std::vector<uint8_t> allowed(N);for(size_t i=0;i<completed;++i){int n=p.cells[i];if(n<0||n>=N||allowed[n]||!p.oracle[n]||p.before[n]!=white)return false;allowed[n]=1;}
 size_t change=0;for(int i=0;i<N;++i){if(completed==p.cells.size()&&allowed[i]!=p.oracle[i])return false;const auto expected=allowed[i]?rgb(p.line.ink):p.before[i];if(c.px[i]!=expected)return false;if(c.px[i]!=p.before[i])++change;if(p.before[i]==black&&c.px[i]!=black)return false;}return change==completed;}
template<class Guard>bool stepGuarded(Canvas& c,Plan& p,size_t amount,Guard mayCommit){if(!amount||p.done>=p.cells.size()||p.rev!=c.rev||!exact(c,p,p.done))return false;const size_t last=(std::min)(p.cells.size(),p.done+amount);
 for(size_t i=p.done;i<last;++i){int n=p.cells[i];if(n<0||n>=N||!p.oracle[n]||c.px[n]!=white)return false;}
 // This check is after all expensive validation, before the short local commit.
 // A segment already admitted is atomic on the UI thread; queued messages affect subsequent segments.
 if(!mayCommit())return false;
 for(size_t i=p.done;i<last;++i)c.px[p.cells[i]]=rgb(p.line.ink);p.done=last;++c.rev;p.rev=c.rev;return exact(c,p,p.done);}
bool step(Canvas& c,Plan& p,size_t amount){return stepGuarded(c,p,amount,[](){return true;});}
enum class Phase{human,wait,preview,draw};
struct Gate {Phase p=Phase::human;uint64_t gen=1,stamp{},expiry{};std::string nonce,id;bool spent{};};
bool canAsk(Gate const& g,bool checked,bool click,bool hasInk,bool busy){return g.p==Phase::human&&checked&&click&&hasInk&&!busy;}
bool bound(Gate const& g,uint64_t version,std::string const& n,std::string const& id,uint64_t rev,uint64_t now){
 const bool jid=id.size()==6&&std::all_of(id.begin(),id.end(),[](char c){return(c>='0'&&c<='9')||(c>='a'&&c<='f');});
 return g.gen==version&&hexNonce(n)&&g.nonce==n&&jid&&g.id==id&&g.stamp==rev&&now<g.expiry;}
bool allowConfirm(Gate const& g,bool click,bool focus,bool live){return g.p==Phase::preview&&!g.spent&&click&&focus&&live;}
bool claim(Gate& g,bool click,bool focus,bool live){if(!allowConfirm(g,click,focus,live))return false;g.spent=true;g.p=Phase::draw;return true;}
constexpr uint64_t DrawBudget=4500;
uint64_t actionDeadline(uint64_t totalExpiry,uint64_t now){
 if(totalExpiry<=now||totalExpiry-now<DrawBudget)return 0;
 return now+DrawBudget;
}
// A preview deadline gates consent, not a subsequently valid action. Neither can extend totalExpiry.
template<class Clock> bool claimTimed(Gate& g,bool click,bool focus,bool live,uint64_t totalExpiry,Clock clock,uint64_t& deadline){
 deadline=0;
 const auto now=clock();
 const auto available=actionDeadline(totalExpiry,now);
 if(!available||now>=g.expiry||!claim(g,click,focus,live))return false;
 deadline=available;
 return true;
}
struct MotionPoint {long x{},y{};bool known{};};
bool motionReclaims(MotionPoint from,MotionPoint to,bool held){
 return held||!from.known||!to.known||from.x!=to.x||from.y!=to.y;
}
bool turnLive(bool appFront,bool generation,bool sameRevision,bool closed,uint64_t now,uint64_t deadline){return !closed&&appFront&&generation&&sameRevision&&now<deadline;}
// The interruption consumes only the current gesture. Motion never starts ink.
enum class Press { reclaim, swallow, ink };
struct Gesture {
 bool painting{}, consumed{};
 void reset() { painting=false; consumed=false; }
 void interrupt(bool held) { painting=false; consumed=held; }
 Press down(Phase phase) {
  if(phase!=Phase::human){interrupt(true);return Press::reclaim;}
  if(consumed)return Press::swallow;
  painting=true;return Press::ink;
 }
 bool move(bool held) {
  if(!held)reset();
  return held&&painting&&!consumed;
 }
};
bool currentImage(bool checked, uint64_t grantedRevision, int grantedOrder, uint64_t revision, int order) {
 return checked&&grantedRevision==revision&&grantedOrder==order&&order>=0&&size_t(order)<orders.size();
}
bool returnTurn(Gate& g,Canvas const& canvas,Plan& p) {
 const bool verified=g.p!=Phase::draw||(p.rev==canvas.rev&&exact(canvas,p,p.done));
 ++g.gen; g.p=Phase::human; g.spent=true; g.nonce.clear(); g.id.clear(); g.expiry=0; g.stamp=0;
 p={};
 return verified;
}
} // namespace paint12
