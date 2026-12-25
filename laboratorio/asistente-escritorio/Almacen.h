#pragma once
#include <windows.h>
#include <string>
#include <string_view>
#include <vector>
#include <cstddef>
#include <cstring>
namespace labstore{
inline bool kind(DWORD attrs,bool directory){return attrs!=INVALID_FILE_ATTRIBUTES&&!(attrs&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DEVICE))&&bool(attrs&FILE_ATTRIBUTE_DIRECTORY)==directory;}
// No traversal of unknown content; inspect only the components of a
// supplied fixed path. Reject UNC/device paths, aliases, reparse points
// and non-fixed drives. Holding these handles prevents directory rename
// while this app's session is active (not a same-user security sandbox).
inline bool localName(std::wstring_view part){
 if(part.empty()||part==L"."||part==L".."||part.back()==L'.'||part.back()==L' ')return false;
 for(wchar_t c:part)if(c<32||c==127||std::wstring_view(L"<>:\"/|?*;").find(c)!=std::wstring_view::npos)return false;
 return true;
}
inline bool localShape(std::wstring_view path){
 if(path.size()<4||path.size()>240||!((path[0]>=L'A'&&path[0]<=L'Z')||(path[0]>=L'a'&&path[0]<=L'z'))||path[1]!=L':'||path[2]!=L'\\')return false;
 size_t at=3;
 while(at<path.size()){
  auto p=path.find(L'\\',at);if(p==path.npos)p=path.size();
  if(!localName(path.substr(at,p-at)))return false;at=p+1;
 }
 return path.back()!=L'\\';
}
struct ChainPin{
 std::vector<HANDLE> handles;
 ChainPin()=default;ChainPin(ChainPin const&)=delete;ChainPin& operator=(ChainPin const&)=delete;
 ~ChainPin(){for(auto h:handles)CloseHandle(h);}
 bool pin(std::wstring const& path){
  if(!handles.empty()||!localShape(path)||GetDriveTypeW(path.substr(0,3).c_str())!=DRIVE_FIXED)return false;
  auto at=path.find(L'\\',3);
  for(;;){
   const auto part=path.substr(0,at);
   HANDLE h=CreateFileW(part.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_BACKUP_SEMANTICS,nullptr);
   if(h==INVALID_HANDLE_VALUE)return false;
   BY_HANDLE_FILE_INFORMATION m{};if(!GetFileInformationByHandle(h,&m)||!kind(m.dwFileAttributes,true)){CloseHandle(h);return false;}
   handles.push_back(h);
   if(at==path.npos)break;at=path.find(L'\\',at+1);
  }return !handles.empty();
 }
};
// Exactly the initialized runtime structure, with only one optional
// current-format receipt. No reading, traversal or relocation of legacy
// pending records or unexpected files. This is a layout gate, not trust
// in executable signatures or an externally enforced workspace sandbox.
inline bool runtimeLayout(std::wstring const& root){
 const wchar_t* dirs[]={L"BridgeLab",L"Preparacion",L"Evidencia",L"Trazas"};
 const wchar_t* files[]={L"BlueSalamanca.exe",L"BlueSalamancaLab.v1",L"Sesion.lock",L"ControlDeUso.lock"};
 WIN32_FIND_DATAW f{};HANDLE h=FindFirstFileW((root+L"\\*").c_str(),&f);if(h==INVALID_HANDLE_VALUE)return false;
 unsigned masks=0;bool good=true;
 do{
  if(!wcscmp(f.cFileName,L".")||!wcscmp(f.cFileName,L".."))continue;
  int i=0;for(;i<4;i++)if(!wcscmp(f.cFileName,dirs[i]))break;
  if(i<4){if(!kind(f.dwFileAttributes,true))good=false;}
  else{
   for(i=0;i<4;i++)if(!wcscmp(f.cFileName,files[i]))break;
   if(i<4){if(!kind(f.dwFileAttributes,false)||(i>0&&(f.nFileSizeHigh||f.nFileSizeLow)))good=false;i+=4;}
   else if(!wcscmp(f.cFileName,L"Pendiente.bs133")&&kind(f.dwFileAttributes,false))i=8;
   else good=false;
  }
  if(!good||i>8||(masks&(1u<<i))){good=false;break;}masks|=1u<<i;
 }while(FindNextFileW(h,&f));DWORD error=GetLastError();FindClose(h);
 return good&&error==ERROR_NO_MORE_FILES&&(masks&255u)==255u;
}

inline bool sameObject(BY_HANDLE_FILE_INFORMATION const&a,BY_HANDLE_FILE_INFORMATION const&b){return a.dwVolumeSerialNumber==b.dwVolumeSerialNumber&&a.nFileIndexHigh==b.nFileIndexHigh&&a.nFileIndexLow==b.nFileIndexLow&&(a.nFileIndexLow||a.nFileIndexHigh);}
inline bool exactEntries(std::wstring const& dir,std::wstring const& allowed,bool dirEntry){
 WIN32_FIND_DATAW f{};auto h=FindFirstFileW((dir+L"\\*").c_str(),&f);if(h==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND&&allowed.empty()&&kind(GetFileAttributesW(dir.c_str()),true);
 unsigned ct=0;bool good=true;do{if(!wcscmp(f.cFileName,L".")||!wcscmp(f.cFileName,L".."))continue;
 if(allowed.empty()||++ct>1||allowed!=f.cFileName||!kind(f.dwFileAttributes,dirEntry)){good=false;break;}
 }while(FindNextFileW(h,&f));DWORD e=GetLastError();FindClose(h);return good&&e==ERROR_NO_MORE_FILES&&ct==(allowed.empty()?0u:1u);}
inline bool plainIdentity(HANDLE h,BY_HANDLE_FILE_INFORMATION& m){return h&&h!=INVALID_HANDLE_VALUE&&GetFileInformationByHandle(h,&m)&&kind(m.dwFileAttributes,false)&&m.nNumberOfLinks==1&&(m.nFileIndexHigh||m.nFileIndexLow);}
inline bool sameFileAt(HANDLE original,std::wstring const& path){
 BY_HANDLE_FILE_INFORMATION a{},b{};if(!plainIdentity(original,a))return false;
 auto q=CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 if(q==INVALID_HANDLE_VALUE)return false;bool same=plainIdentity(q,b)&&sameObject(a,b);CloseHandle(q);return same;}
inline bool renameExclusive(HANDLE known,std::wstring const& dest){
 if(known==INVALID_HANDLE_VALUE||!known||dest.empty()||dest.size()>32000)return false;
 const size_t n=offsetof(FILE_RENAME_INFO,FileName)+dest.size()*sizeof(wchar_t);std::vector<BYTE> buf(n+sizeof(wchar_t),0);
 auto info=reinterpret_cast<FILE_RENAME_INFO*>(buf.data());info->ReplaceIfExists=FALSE;info->RootDirectory=nullptr;
 info->FileNameLength=DWORD(dest.size()*sizeof(wchar_t));memcpy(info->FileName,dest.data(),info->FileNameLength);
 return SetFileInformationByHandle(known,FileRenameInfo,info,DWORD(n))!=FALSE;}
inline bool archiveExact(HANDLE original,std::wstring const& source,std::wstring const& dest){
 if(!sameFileAt(original,source)||dest.size()>32000)return false;auto q=CreateFileW(source.c_str(),DELETE|FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 if(q==INVALID_HANDLE_VALUE)return false;BY_HANDLE_FILE_INFORMATION a{},b{};bool same=plainIdentity(original,a)&&plainIdentity(q,b)&&sameObject(a,b);
 bool moved=same&&renameExclusive(q,dest);
 CloseHandle(q);return moved&&sameFileAt(original,dest);}
}
