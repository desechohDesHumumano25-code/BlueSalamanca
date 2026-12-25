#pragma once
#include <appmodel.h>
#include <shobjidl.h>
#include <dwmapi.h>
#include <appxpackaging.h>
#include <shlwapi.h>
#include <wbemidl.h>
#pragma comment(lib,"wbemuuid.lib")
#pragma comment(lib,"shlwapi.lib")
// No shell interpreter, no supplied executable path, arguments, links, or fallback launch.
namespace calc10 {
constexpr wchar_t Family[]=L"Microsoft.WindowsCalculator_8wekyb3d8bbwe", App[]=L"Microsoft.WindowsCalculator_8wekyb3d8bbwe!App";
struct Pkg{PACKAGE_INFO_REFERENCE r{};~Pkg(){if(r)ClosePackageInfo(r);}};
bool registered(std::wstring& full){UINT32 size{},n{};auto e=FindPackagesByPackageFamily(Family,PACKAGE_FILTER_HEAD,&n,nullptr,&size,nullptr,nullptr);
 if(e!=ERROR_INSUFFICIENT_BUFFER||n!=1||!size||size>2048)return false;std::vector<wchar_t> buf(size);PWSTR item{};UINT32 flags{};
 e=FindPackagesByPackageFamily(Family,PACKAGE_FILTER_HEAD,&n,&item,&size,buf.data(),&flags);
 if(e!=ERROR_SUCCESS||n!=1||!item||(flags&PACKAGE_PROPERTY_DEVELOPMENT_MODE))return false;
 full=item;wchar_t actual[PACKAGE_FAMILY_NAME_MAX_LENGTH+1]{};UINT32 cap=ARRAYSIZE(actual);
 if(PackageFamilyNameFromFullName(full.c_str(),&cap,actual)!=ERROR_SUCCESS||wcscmp(actual,Family))return false;
 Pkg p;if(OpenPackageInfoByFullName(full.c_str(),0,&p.r)!=ERROR_SUCCESS)return false;UINT32 bytes{},num{};
 e=GetPackageApplicationIds(p.r,&bytes,nullptr,&num);if(e!=ERROR_INSUFFICIENT_BUFFER||bytes<sizeof(PWSTR)||bytes>65536||!num||num>32)return false;
 std::vector<BYTE> ids(bytes);if(GetPackageApplicationIds(p.r,&bytes,ids.data(),&num)!=ERROR_SUCCESS)return false;auto table=reinterpret_cast<PCWSTR const*>(ids.data());
 unsigned found=0;for(UINT32 i=0;i<num;++i)if(table[i]&&!wcscmp(table[i],App))++found;return found==1;}
HRESULT state(std::wstring const& full,PACKAGE_EXECUTION_STATE& result){
 winrt::com_ptr<IPackageDebugSettings> info;auto hr=CoCreateInstance(CLSID_PackageDebugSettings,nullptr,CLSCTX_INPROC_SERVER,__uuidof(IPackageDebugSettings),info.put_void());
 return FAILED(hr)?hr:info->GetPackageExecutionState(full.c_str(),&result);}
bool safeBefore(bool identityOK,HRESULT hr,PACKAGE_EXECUTION_STATE s,bool anyWindow){
 return identityOK&&SUCCEEDED(hr)&&s==PES_TERMINATED&&!anyWindow;}
constexpr wchar_t const* names[]={L"Calculadora",L"Calculator"};
bool preWindow(){for(auto n:names)for(auto cls:{L"ApplicationFrameWindow",L"Windows.UI.Core.CoreWindow"})
 if(FindWindowExW(nullptr,nullptr,cls,n))return true;return false;}
bool modernPair(bool created,bool pkgOK,bool unique,bool samePID,bool bothVisible,bool uncloaked,bool ownedRoot){
 return created&&pkgOK&&unique&&samePID&&bothVisible&&uncloaked&&ownedRoot;}
bool bornNew(FILETIME ct,FILETIME before,FILETIME after){return CompareFileTime(&ct,&before)>=0&&CompareFileTime(&ct,&after)<=0&&(ct.dwLowDateTime||ct.dwHighDateTime);}
bool processIdentity(HANDLE h,std::wstring const& full){wchar_t pn[PACKAGE_FULL_NAME_MAX_LENGTH+1]{},app[256]{};UINT32 n=ARRAYSIZE(pn),m=ARRAYSIZE(app);
 return GetPackageFullName(h,&n,pn)==ERROR_SUCCESS&&!wcscmp(pn,full.c_str())&&GetApplicationUserModelId(h,&m,app)==ERROR_SUCCESS&&!wcscmp(app,App);}
bool frameHost(HWND root){DWORD pid{};if(!GetWindowThreadProcessId(root,&pid)||!pid)return false;WinHandle ps(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid));if(!ps.h)return false;
 wchar_t sys[MAX_PATH]{},exe[32768]{};auto n=GetSystemDirectoryW(sys,ARRAYSIZE(sys));DWORD m=ARRAYSIZE(exe);if(!n||n>=ARRAYSIZE(sys)||!QueryFullProcessImageNameW(ps.h,0,exe,&m))return false;
 auto fixed=std::wstring(sys)+L"\\ApplicationFrameHost.exe";if(_wcsicmp(exe,fixed.c_str()))return false;
 BY_HANDLE_FILE_INFORMATION a{},b{};return imageIdentity(fixed.c_str(),a)&&imageIdentity(exe,b)&&sameImage(a,b);}
struct Pair{HWND frame{},core{};explicit operator bool()const{return frame&&core;}};
Pair find(DWORD pid){Pair pair;unsigned frames=0,good=0;for(auto title:names){HWND w{};while((w=FindWindowExW(nullptr,w,L"ApplicationFrameWindow",title))){
  if(++frames>1)return{};HWND c{};unsigned count=0;
  while((c=FindWindowExW(w,c,L"Windows.UI.Core.CoreWindow",nullptr))){if(++count>1)return{};DWORD childPid{};if(!GetWindowThreadProcessId(c,&childPid)||childPid!=pid)continue;
   DWORD cloak=1;RECT a{},b{};bool visible=IsWindowVisible(w)&&!IsIconic(w)&&IsWindowVisible(c)&&GetWindowRect(w,&a)&&GetWindowRect(c,&b)&&!IsRectEmpty(&a)&&!IsRectEmpty(&b);
   bool clear=SUCCEEDED(DwmGetWindowAttribute(w,DWMWA_CLOAKED,&cloak,sizeof(cloak)))&&!cloak;
   if(modernPair(true,true,true,childPid==pid,visible,clear,GetParent(c)==w&&GetAncestor(c,GA_ROOT)==w&&GetAncestor(w,GA_ROOT)==w&&!GetWindow(w,GW_OWNER))&&frameHost(w)){pair={w,c};++good;}
 }}}return frames==1&&good==1?pair:Pair{};}

enum class Presence {absent,present,unknown};
struct Strings {PWSTR p{};~Strings(){if(p)CoTaskMemFree(p);}};
struct BText {BSTR v{};BText(wchar_t const* x):v(SysAllocString(x)){}~BText(){SysFreeString(v);}};
bool knownExe(std::wstring_view name){return name==L"CalculatorApp.exe"||name==L"Calculator.exe";}
bool entryExecutable(std::wstring const& full,std::wstring& name,std::wstring& absolute){
 // Only the registered main package's exact AppxManifest.xml; no directory scan or other manifest.
 UINT32 n{};auto e=GetPackagePathByFullName(full.c_str(),&n,nullptr);
 if(e!=ERROR_INSUFFICIENT_BUFFER||!n||n>32700)return false;std::vector<wchar_t> root(n);
 if(GetPackagePathByFullName(full.c_str(),&n,root.data())!=ERROR_SUCCESS)return false;
 auto manifest=std::wstring(root.data())+L"\\AppxManifest.xml";winrt::com_ptr<IStream> file;
 if(FAILED(SHCreateStreamOnFileEx(manifest.c_str(),STGM_READ|STGM_SHARE_DENY_WRITE,FILE_ATTRIBUTE_NORMAL,FALSE,nullptr,file.put())))return false;
 winrt::com_ptr<IAppxFactory> factory;if(FAILED(CoCreateInstance(CLSID_AppxFactory,nullptr,CLSCTX_INPROC_SERVER,__uuidof(IAppxFactory),factory.put_void())))return false;
 winrt::com_ptr<IAppxManifestReader> reader;if(FAILED(factory->CreateManifestReader(file.get(),reader.put())))return false;
 winrt::com_ptr<IAppxManifestApplicationsEnumerator> apps;if(FAILED(reader->GetApplications(apps.put())))return false;
 BOOL more=FALSE;if(FAILED(apps->GetHasCurrent(&more)))return false;int seen=0,matches=0;
 while(more){if(++seen>32)return false;winrt::com_ptr<IAppxManifestApplication> a;Strings id;
 if(FAILED(apps->GetCurrent(a.put()))||FAILED(a->GetStringValue(L"Id",&id.p))||!id.p)return false;
 if(!wcscmp(id.p,L"App")){Strings exeName;if(FAILED(a->GetStringValue(L"Executable",&exeName.p))||!exeName.p||!knownExe(exeName.p))return false;
  ++matches;name=exeName.p;absolute=std::wstring(root.data())+L"\\"+name;}
 if(FAILED(apps->MoveNext(&more)))return false;}return matches==1;}
Presence processExists(std::wstring_view registered){
 if(!knownExe(registered))return Presence::unknown;
 // Fixed local provider, exact filename only. Retrieve at most one boolean-equivalent match.
 // No process paths, accounts, command lines or enumeration delivered to this program.
 winrt::com_ptr<IWbemLocator> loc;HRESULT hr=CoCreateInstance(CLSID_WbemLocator,nullptr,CLSCTX_INPROC_SERVER,__uuidof(IWbemLocator),loc.put_void());
 if(FAILED(hr))return Presence::unknown;BText ns(L"ROOT\\CIMV2"),lang(L"WQL"),filter(registered==L"CalculatorApp.exe"?
  L"SELECT Name FROM Win32_Process WHERE Name = 'CalculatorApp.exe'":L"SELECT Name FROM Win32_Process WHERE Name = 'Calculator.exe'");
 if(!ns.v||!lang.v||!filter.v)return Presence::unknown;winrt::com_ptr<IWbemServices> svc;
 if(FAILED(loc->ConnectServer(ns.v,nullptr,nullptr,nullptr,WBEM_FLAG_CONNECT_USE_MAX_WAIT,nullptr,nullptr,svc.put())))return Presence::unknown;
 if(FAILED(CoSetProxyBlanket(svc.get(),RPC_C_AUTHN_WINNT,RPC_C_AUTHZ_NONE,nullptr,RPC_C_AUTHN_LEVEL_CALL,RPC_C_IMP_LEVEL_IMPERSONATE,nullptr,EOAC_NONE)))return Presence::unknown;
 winrt::com_ptr<IEnumWbemClassObject> result;
 if(FAILED(svc->ExecQuery(lang.v,filter.v,WBEM_FLAG_FORWARD_ONLY|WBEM_FLAG_RETURN_IMMEDIATELY,nullptr,result.put())))return Presence::unknown;
 ULONG count=0;winrt::com_ptr<IWbemClassObject> ignored;hr=result->Next(2000,1,ignored.put(),&count);
 if(hr==WBEM_S_NO_ERROR&&count==1&&ignored)return Presence::present;
 if(hr==WBEM_S_FALSE&&!count&&!ignored)return Presence::absent;
 return Presence::unknown;}
bool allowedPreflight(bool approved,HRESULT statusHR,PACKAGE_EXECUTION_STATE s,Presence presence,bool hasWindow){
 const bool knownState=statusHR==E_NOTIMPL||(SUCCEEDED(statusHR)&&s==PES_TERMINATED);
 return approved&&knownState&&presence==Presence::absent&&!hasWindow;}
bool isRegisteredImage(HANDLE proc,std::wstring const& expected){wchar_t actual[32768]{};DWORD n=ARRAYSIZE(actual);return QueryFullProcessImageNameW(proc,0,actual,&n)&&!_wcsicmp(actual,expected.c_str());}

struct Outcome{std::wstring message;DWORD pid{};bool verified{},issued{};};
struct Apartment{HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);~Apartment(){if(SUCCEEDED(hr))CoUninitialize();}};
std::wstring hex(HRESULT hr){wchar_t s[16]{};swprintf_s(s,L"0x%08lX",(unsigned long)hr);return s;}
} // namespace calc10
