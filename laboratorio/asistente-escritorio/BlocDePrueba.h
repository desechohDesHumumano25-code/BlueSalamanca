// Identity and file verification adapted from the laboratory SalamancaBlocNotas2/DestinoPropio.h.
// Only launches a system Notepad with no arguments. No document API, no text reading,
// no input injection and no enumeration outside its newly created primary thread.
struct OwnedNotepad{HANDLE handle{};DWORD pid{},tid{};FILETIME born{};HWND root{},edit{};bool used{},bound{};DWORD initialChars{};
 ~OwnedNotepad(){if(handle)CloseHandle(handle);} // The user's Notepad is never closed.
} owned;
bool imageIdentity(wchar_t const* path,BY_HANDLE_FILE_INFORMATION& info){
 HANDLE file=CreateFileW(path,FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(file==INVALID_HANDLE_VALUE)return false;bool ok=GetFileInformationByHandle(file,&info)&&!(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));CloseHandle(file);return ok;}
bool sameImage(BY_HANDLE_FILE_INFORMATION const& a,BY_HANDLE_FILE_INFORMATION const& b){
 return a.dwVolumeSerialNumber==b.dwVolumeSerialNumber&&a.nFileIndexHigh==b.nFileIndexHigh&&a.nFileIndexLow==b.nFileIndexLow;}
bool unelevated(HANDLE proc){HANDLE tok{};TOKEN_ELEVATION el{};DWORD n{};if(!OpenProcessToken(proc,TOKEN_QUERY,&tok))return false;
 bool ok=GetTokenInformation(tok,TokenElevation,&el,sizeof(el),&n)&&!el.TokenIsElevated;CloseHandle(tok);return ok;}
bool eligibleBuild(DWORD major,DWORD build){return major==10&&build>=19041&&build<=19045;}
bool classicWindows10(){using GetVersionPtr=LONG(WINAPI*)(OSVERSIONINFOW*);GetVersionPtr ver{};
 auto raw=GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"RtlGetVersion");static_assert(sizeof(ver)==sizeof(raw));memcpy(&ver,&raw,sizeof(ver));
 OSVERSIONINFOW v{};v.dwOSVersionInfoSize=sizeof(v);return ver&&ver(&v)==0&&eligibleBuild(v.dwMajorVersion,v.dwBuildNumber);}
bool startNotepad(){
 if(owned.used)return false;owned.used=true;if(!classicWindows10()||!unelevated(GetCurrentProcess()))return false;
 wchar_t sys[32768]{};UINT n=GetSystemDirectoryW(sys,32768);if(!n||n>32750)return false;std::wstring exe(sys,n);exe+=L"\\notepad.exe";
 BY_HANDLE_FILE_INFORMATION known{};if(!imageIdentity(exe.c_str(),known))return false;
 STARTUPINFOW st{};st.cb=sizeof(st);PROCESS_INFORMATION pi{};if(!CreateProcessW(exe.c_str(),nullptr,nullptr,nullptr,FALSE,0,nullptr,sys,&st,&pi))return false;
 owned.handle=pi.hProcess;owned.pid=pi.dwProcessId;owned.tid=pi.dwThreadId;CloseHandle(pi.hThread);
 FILETIME e{},k{},u{};wchar_t actual[32768]{};DWORD actualLen=32768;BY_HANDLE_FILE_INFORMATION ident{};
 return unelevated(owned.handle)&&GetProcessTimes(owned.handle,&owned.born,&e,&k,&u)&&QueryFullProcessImageNameW(owned.handle,0,actual,&actualLen)
 &&CompareStringOrdinal(exe.c_str(),-1,actual,-1,TRUE)==CSTR_EQUAL&&imageIdentity(actual,ident)&&sameImage(known,ident);}
bool alive(){FILETIME ct{},e{},k{},u{};return owned.handle&&GetProcessId(owned.handle)==owned.pid&&WaitForSingleObject(owned.handle,0)==WAIT_TIMEOUT&&
 GetProcessTimes(owned.handle,&ct,&e,&k,&u)&&CompareFileTime(&ct,&owned.born)==0;}
bool ours(HWND w){DWORD pid{};DWORD tid=w?GetWindowThreadProcessId(w,&pid):0;return tid&&tid==owned.tid&&pid==owned.pid;}
bool clazz(HWND w,wchar_t const* cls){wchar_t s[64]{};return w&&GetClassNameW(w,s,64)>0&&lstrcmpiW(s,cls)==0;}
bool editStyle(LONG_PTR s){return (s&ES_MULTILINE)&&!(s&(ES_PASSWORD|ES_READONLY|WS_DISABLED));}
bool untitled(wchar_t const* raw,bool star){if(!raw||!*raw)return false;if(star&&*raw==L'*')++raw;
 const wchar_t* allowed[]={L"Untitled - Notepad",L"Sin t\u00edtulo: Bloc de notas",L"Sin t\u00edtulo - Bloc de notas"};
 for(auto v:allowed)if(CompareStringOrdinal(raw,-1,v,-1,TRUE)==CSTR_EQUAL)return true;return false;}
bool captionOK(HWND w,bool star){if(!ours(w))return false;wchar_t text[128]{};int n=GetWindowTextW(w,text,128);
 bool ok=n>0&&n<127&&untitled(text,star);SecureZeroMemory(text,sizeof(text));return ok;}
struct Candidate{int hits{},other{};HWND root{};};
BOOL CALLBACK sameLaunchedThread(HWND w,LPARAM l){auto& c=*reinterpret_cast<Candidate*>(l);
 if(!ours(w)||!IsWindowVisible(w))return TRUE;
 if(GetAncestor(w,GA_ROOT)==w&&!GetWindow(w,GW_OWNER)&&clazz(w,L"Notepad")){c.root=w;++c.hits;}else ++c.other;return TRUE;}
bool uniqueRoot(Candidate const& c){return c.hits==1&&!c.other&&c.root;}
bool structure(HWND root,HWND edit){
 if(!alive()||!ours(root)||!ours(edit)||!clazz(root,L"Notepad")||!clazz(edit,L"Edit")||
 GetParent(edit)!=root||GetAncestor(edit,GA_ROOT)!=root||GetWindow(root,GW_OWNER)||GetLastActivePopup(root)!=root||
 !IsWindowVisible(root)||IsIconic(root)||!IsWindowVisible(edit)||!IsWindowEnabled(root)||!IsWindowEnabled(edit)||
 !editStyle(GetWindowLongPtrW(edit,GWL_STYLE)))return false;
 return FindWindowExW(root,nullptr,L"Edit",nullptr)==edit&&!FindWindowExW(root,edit,L"Edit",nullptr);}
bool lengthAndLines(HWND edit,DWORD& length,DWORD& lines){
 if(!ours(edit)||!clazz(edit,L"Edit"))return false;DWORD_PTR n{},l{};
 if(!SendMessageTimeoutW(edit,WM_GETTEXTLENGTH,0,0,SMTO_BLOCK|SMTO_ABORTIFHUNG,150,&n)||
    !SendMessageTimeoutW(edit,EM_GETLINECOUNT,0,0,SMTO_BLOCK|SMTO_ABORTIFHUNG,150,&l)||n>MAXDWORD||l>MAXDWORD)return false;
 length=DWORD(n);lines=DWORD(l);return true;}
bool documentShape(bool initial,DWORD chars,DWORD lines){return lines==1&&(initial?chars==0:chars>=1&&chars<=128);}
bool bindNewBlank(){if(owned.bound||!alive())return false;Candidate c{};if(!EnumThreadWindows(owned.tid,sameLaunchedThread,reinterpret_cast<LPARAM>(&c))||!uniqueRoot(c))return false;
 HWND e=FindWindowExW(c.root,nullptr,L"Edit",nullptr);DWORD n{},l{};
 if(!structure(c.root,e)||!captionOK(c.root,false)||!lengthAndLines(e,n,l)||!documentShape(true,n,l))return false;
 owned.root=c.root;owned.edit=e;owned.bound=true;return true;}
bool readyDocument(DWORD* length=nullptr){if(!owned.bound||!structure(owned.root,owned.edit)||!captionOK(owned.root,true))return false;
 DWORD n{},l{};if(!lengthAndLines(owned.edit,n,l)||!documentShape(false,n,l))return false;if(length)*length=n;return true;}
