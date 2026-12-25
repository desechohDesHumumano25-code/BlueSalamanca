#pragma once
#include <shlobj.h>
#include <memory>
#include <algorithm>
#include <iterator>
#include <vector>
#include <string>
// Only four explicitly configured, non-secret executable/script paths are read.
// No shell expansion, registry searches, PATH discovery or credential stores.
inline bool ordinaryDir(DWORD a){return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY)&&!(a&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DEVICE));}
inline bool plainFile(DWORD a){return a!=INVALID_FILE_ATTRIBUTES&&!(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DEVICE));}
inline bool missing(DWORD e){return e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND;}
struct LocalCheck {
 std::wstring python,bridge,codex,git;
 std::wstring windows,sys,profile,local,roaming,temp;
 DWORD error{};wchar_t const* component=L"preflight";bool ready=false;
 std::vector<std::shared_ptr<WinHandle>> pins;
};
namespace depPortable {
inline bool pathSyntax(std::wstring_view p){
 if(p.size()<4||p.size()>=260||!((p[0]>=L'A'&&p[0]<=L'Z')||(p[0]>=L'a'&&p[0]<=L'z'))||p[1]!=L':'||p[2]!=L'\\'||p.back()==L'\\')return false;
 size_t a=3;
 for(size_t i=3;i<=p.size();++i){
  if(i!=p.size()&&p[i]!=L'\\'){
   if(p[i]<32||p[i]==L';'||std::wstring_view(L"/:<>\"|?*").find(p[i])!=std::wstring_view::npos)return false;
   continue;
  }
  if(i==a||p[i-1]==L'.'||p[i-1]==L' ')return false;
  if(p[a]==L' ')return false;
  a=i+1;
 }
 return true;
}
inline std::wstring parent(std::wstring const& p){
 const auto cut=p.find_last_of(L'\\');if(cut==p.npos)return{};return p.substr(0,cut==2?3:cut);
}
inline bool named(std::wstring const& p,wchar_t const* expected){
 auto slash=p.find_last_of(L'\\');return slash!=p.npos&&CompareStringOrdinal(p.c_str()+slash+1,-1,expected,-1,TRUE)==CSTR_EQUAL;
}
inline std::wstring variable(wchar_t const* n){
 wchar_t b[260]{};DWORD len=GetEnvironmentVariableW(n,b,DWORD(std::size(b)));
 if(!len||len>=std::size(b))return {};return std::wstring(b,len);
}
inline std::wstring known(REFKNOWNFOLDERID id){
 PWSTR path=nullptr;
 const auto hr=SHGetKnownFolderPath(id,KF_FLAG_DEFAULT,nullptr,&path);std::wstring p;
 if(SUCCEEDED(hr)&&path)p=path;if(path)CoTaskMemFree(path);return p;
}
inline std::wstring systemPath(bool sys){
 wchar_t b[260]{};auto len=sys?GetSystemDirectoryW(b,UINT(std::size(b))):GetWindowsDirectoryW(b,UINT(std::size(b)));
 if(!len||len>=std::size(b))return{};return std::wstring(b,len);
}
inline bool pin(LocalCheck& c,std::wstring const& p,bool directory){
 auto h=std::make_shared<WinHandle>(CreateFileW(p.c_str(),FILE_READ_ATTRIBUTES,
     directory?(FILE_SHARE_READ|FILE_SHARE_WRITE):FILE_SHARE_READ,nullptr,OPEN_EXISTING,
     FILE_FLAG_OPEN_REPARSE_POINT|(directory?FILE_FLAG_BACKUP_SEMANTICS:0),nullptr));
 BY_HANDLE_FILE_INFORMATION info{};
 if(h->h==INVALID_HANDLE_VALUE||!GetFileInformationByHandle(h->h,&info)||
    !(directory?ordinaryDir(info.dwFileAttributes):plainFile(info.dwFileAttributes)))return false;
 c.pins.push_back(std::move(h));return true;
}
inline bool pinPath(LocalCheck& c,std::wstring const& p,bool directory){
 if(!pathSyntax(p))return false;
 // Pin each ancestor before descending; refuse reparse points and hold handles
 // without FILE_SHARE_DELETE until all related helper calls finish.
 if(GetDriveTypeW(p.substr(0,3).c_str())!=DRIVE_FIXED)return false;
 if(!pin(c,p.substr(0,3),true))return false;
 for(size_t i=3;(i=p.find(L'\\',i))!=std::wstring::npos;++i)if(!pin(c,p.substr(0,i),true))return false;
 return pin(c,p,directory);
}
inline bool executable(std::wstring const& p){
 DWORD type{};return GetBinaryTypeW(p.c_str(),&type)&&(type==SCS_32BIT_BINARY||type==SCS_64BIT_BINARY);
}
inline LocalCheck fixturePaths(){
 LocalCheck c;c.python=L"C:\\Fixture\\python.exe";c.bridge=L"C:\\Fixture\\codex_dot_bridge.py";c.codex=L"C:\\Fixture\\codex.exe";c.git=L"C:\\Fixture\\git.exe";
 c.windows=L"C:\\Fixture\\Windows";c.sys=c.windows+L"\\System32";c.profile=L"C:\\Fixture\\Profile";c.local=c.profile+L"\\Local";c.roaming=c.profile+L"\\Roaming";c.temp=c.local+L"\\Temp";
 return c; // never ready: cannot be used by actual callCLI.
}
}
inline LocalCheck preflight(){
 LocalCheck c;
 struct Spec {wchar_t const* env;wchar_t const* name;std::wstring* value;bool exe;};
 const Spec entries[]={{L"BLUESALAMANCA_PYTHON",L"python.exe",&c.python,true},
   {L"BLUESALAMANCA_BRIDGE_SCRIPT",L"codex_dot_bridge.py",&c.bridge,false},
   {L"BLUESALAMANCA_CODEX_EXE",L"codex.exe",&c.codex,true},{L"BLUESALAMANCA_GIT_EXE",L"git.exe",&c.git,true}};
 for(auto const& e:entries){
  *e.value=depPortable::variable(e.env);c.component=e.env;
  if(e.value->empty()){c.error=ERROR_FILE_NOT_FOUND;return c;}
  if(!depPortable::named(*e.value,e.name)||!depPortable::pinPath(c,*e.value,false)||
      (e.exe&&!depPortable::executable(*e.value))){c.error=ERROR_ACCESS_DENIED;return c;}
 }
 // Windows supplies these standard folders; no user's credential files or inherited
 // environment block are opened. Only metadata is checked for ordinary directories.
 c.component=L"directorios locales de Windows";
 c.windows=depPortable::systemPath(false);c.sys=depPortable::systemPath(true);
 c.profile=depPortable::known(FOLDERID_Profile);c.local=depPortable::known(FOLDERID_LocalAppData);
 c.roaming=depPortable::known(FOLDERID_RoamingAppData);c.temp=c.local+L"\\Temp";
 for(auto const* p:{&c.windows,&c.sys,&c.profile,&c.local,&c.roaming,&c.temp})
  if(!depPortable::pinPath(c,*p,true)){c.error=ERROR_ACCESS_DENIED;return c;}
 c.ready=true;c.component=L"preflight";return c;
}
