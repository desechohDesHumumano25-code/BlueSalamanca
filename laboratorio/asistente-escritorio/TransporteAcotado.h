#pragma once
// Inherited stdout is dedicated to this exact process launch. The collector owns
// neither handle. Never pass a remote/Codex process or a PID obtained by scanning.
inline Output collectBounded(Operation op,HANDLE proc,HANDLE rd,Check interested,
 DWORD waitMax=WaitProcessLimit,DWORD sendMax=20000,DWORD isoMax=5000){
 constexpr size_t retain=16384;
 constexpr DWORD quantum=4096,poll=10,reap=1000;
 Output r;r.launched=true;
 const DWORD budget=op==Operation::wait?waitMax:op==Operation::delegate?sendMax:isoMax;
 const auto start=GetTickCount64();
 bool eof=false,overflow=false,done=false;
 char bytes[quantum]{};
 auto finish=[&](){
  DWORD code=STILL_ACTIVE;
  if(!GetExitCodeProcess(proc,&code))return false;
  r.exitAt=qpc();r.exitCode=code;r.ended=true;
  return true;
 };
 auto abort=[&](Why why){
  r.text.clear();r.reason=why;
  // This terminates only the directly launched, private CLI helper. Neither
  // its descendants, nor a remote job, are known to have stopped here.
  if(!done){
   auto w=WaitForSingleObject(proc,0);
   if(w==WAIT_TIMEOUT){
    (void)TerminateProcess(proc,ERROR_CANCELLED);
    w=WaitForSingleObject(proc,reap);
   }
   if(w!=WAIT_OBJECT_0||!finish()){
    r.reason=Why::helperUncertain;return r;
   }
  }
  r.readAt=qpc();
  return r;
 };
 for(;;){
  // Bound the work even if a producer continually fills the pipe.
  if(interested&&!interested())return abort(Why::cancelledLocal);
  auto age=GetTickCount64()-start;
  if(age>=budget)return abort(Why::watchdog);
  if(!done){
   const auto w=WaitForSingleObject(proc,0);
   if(w==WAIT_OBJECT_0){if(!finish())return abort(Why::readError);done=true;}
   else if(w!=WAIT_TIMEOUT)return abort(Why::readError);
  }
  if(!eof){
   DWORD avail=0;
   if(!PeekNamedPipe(rd,nullptr,0,nullptr,&avail,nullptr)){
    if(GetLastError()!=ERROR_BROKEN_PIPE)return abort(Why::readError);
    eof=true;
   }else if(avail){
    // Anonymous pipe has one reader, so no competing consumer of peeked bytes.
    const DWORD request=(std::min)(avail,quantum);DWORD got=0;
    if(!ReadFile(rd,bytes,request,&got,nullptr)||!got||got>request)
     return abort(Why::readError);
    if(!overflow){
     if(got>retain-r.text.size()){overflow=true;r.text.clear();}
     else r.text.append(bytes,got);
    }
    SecureZeroMemory(bytes,got);
    continue;
   }
  }
  // Successful output requires process exit AND exhaustion of the complete
  // stdout stream. Another inherited writer keeping it open is not success.
  if(done&&eof){
   r.readAt=qpc();r.reason=overflow?Why::oversize:r.text.empty()?Why::empty:Why::ok;
   return r;
  }
  const auto nap=DWORD((std::min)(uint64_t(poll),uint64_t(budget-age)));
  if(done)Sleep(nap);
  else{
   auto w=WaitForSingleObject(proc,nap);
   if(w!=WAIT_OBJECT_0&&w!=WAIT_TIMEOUT)return abort(Why::readError);
  }
 }
}

namespace transport132{
inline bool fixtureArg(std::wstring_view a){
 return a==L"--pipe-fixture-exact"||a==L"--pipe-fixture-large"||
        a==L"--pipe-fixture-stall"||a==L"--pipe-fixture-small";
}
inline int fixture(std::wstring_view a){
 // Test helper ONLY: constant synthetic stdout, no inputs, disk or network.
 if(!fixtureArg(a))return 2;
 const DWORD n=a==L"--pipe-fixture-large"?262144:a==L"--pipe-fixture-exact"?16384:17;
 char bytes[4096];memset(bytes,'Q',sizeof(bytes));
 HANDLE out=GetStdHandle(STD_OUTPUT_HANDLE);
 for(DWORD written=0;written<n;){
  DWORD count=0;
  if(!WriteFile(out,bytes,(std::min)(DWORD(sizeof(bytes)),n-written),&count,nullptr)||!count)return 3;
  written+=count;
 }
 if(a==L"--pipe-fixture-stall")Sleep(10000);
 return 0;
}
inline bool runFixture(std::wstring_view arg,Operation op,Check cancel,
 DWORD milliseconds,Output& out){
 if(!fixtureArg(arg))return false;
 std::vector<wchar_t> path(32768);
 const auto n=GetModuleFileNameW(nullptr,path.data(),DWORD(path.size()));
 if(!n||n>=path.size())return false;
 std::wstring exe(path.data(),n);
 SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
 WinHandle rd,wr,nul,p,t;
 if(!CreatePipe(&rd.h,&wr.h,&sa,4096)||!SetHandleInformation(rd.h,HANDLE_FLAG_INHERIT,0))return false;
 nul.h=CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
 if(nul.h==INVALID_HANDLE_VALUE)return false;
 STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
 si.StartupInfo.hStdInput=si.StartupInfo.hStdError=nul.h;si.StartupInfo.hStdOutput=wr.h;
 SIZE_T size{};InitializeProcThreadAttributeList(nullptr,1,0,&size);AttrList list;
 list.ptr=static_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(HeapAlloc(GetProcessHeap(),0,size));
 if(!list.ptr||!InitializeProcThreadAttributeList(list.ptr,1,0,&size))return false;
 list.init=true;HANDLE handles[]={nul.h,wr.h};
 if(!UpdateProcThreadAttribute(list.ptr,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,handles,sizeof(handles),nullptr,nullptr))return false;
 si.lpAttributeList=list.ptr;
 PROCESS_INFORMATION pi{};
 // GUI wWinMain receives the unparsed remainder; fixtureArg has already allowlisted this fixed hyphenated token.
 auto line=argsQuote(exe)+L" "+std::wstring(arg);
 if(!CreateProcessW(exe.c_str(),line.data(),nullptr,nullptr,TRUE,
    CREATE_SUSPENDED|CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,nullptr,nullptr,&si.StartupInfo,&pi))return false;
 p.h=pi.hProcess;t.h=pi.hThread;
 wr.close();nul.close();
 // Verify image path before allowing the synthetic producer to run.
 std::vector<wchar_t> actual(32768);DWORD len=DWORD(actual.size());
 if(!QueryFullProcessImageNameW(p.h,0,actual.data(),&len)||
    CompareStringOrdinal(actual.data(),int(len),exe.c_str(),int(exe.size()),TRUE)!=CSTR_EQUAL||
    ResumeThread(t.h)!=1){
  (void)TerminateProcess(p.h,ERROR_CANCELLED);(void)WaitForSingleObject(p.h,1000);return false;
 }
 out=collectBounded(op,p.h,rd.h,cancel,milliseconds,milliseconds,milliseconds);
 // Never return a passing fixture while the helper is still running.
 return WaitForSingleObject(p.h,0)==WAIT_OBJECT_0;
}
inline int selftest(){
 int total=0,failed=0;
 auto check=[&](bool pass,char const* name){
  ++total;failed+=!pass;std::string s=(pass?"PASS ":"FAIL ")+std::string(name)+"\r\n";
  DWORD n=0;WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),s.data(),DWORD(s.size()),&n,nullptr);
 };
 Output a,b,c,d,e;
 auto textOK=[](Output const& o,size_t size){
  return o.launched&&o.ended&&o.exitCode==0&&o.reason==Why::ok&&o.text==std::string(size,'Q')&&o.exitAt&&o.readAt>=o.exitAt;
 };
 check(runFixture(L"--pipe-fixture-exact",Operation::wait,{},12000,a)&&textOK(a,16384),"T132_01_exact_16KiB_full_pipe_output");
 check(runFixture(L"--pipe-fixture-large",Operation::delegate,{},12000,b)&&b.ended&&b.exitCode==0&&b.reason==Why::oversize&&b.text.empty(),"T132_02_256KiB_producer_drained_no_partial_acceptance");
 const auto start=GetTickCount64();
 bool ended=runFixture(L"--pipe-fixture-stall",Operation::delegate,{},600,c);
 check(ended&&c.ended&&c.reason==Why::watchdog&&c.text.empty()&&GetTickCount64()-start<5000,"T132_03_delegate_stall_bounded_exact_helper_reaped");
 const auto t=GetTickCount64();
 bool cancelled=runFixture(L"--pipe-fixture-stall",Operation::wait,[&](){return GetTickCount64()-t<800;},12000,d);
 check(cancelled&&d.ended&&d.reason==Why::cancelledLocal&&d.text.empty(),"T132_04_cancelled_wait_no_partial_acceptance_helper_reaped");
 check(runFixture(L"--pipe-fixture-small",Operation::gitIsolation,{},12000,e)&&textOK(e,17),"T132_05_small_stdout_exit_and_EOF");
 std::string s="TOTAL "+std::to_string(total-failed)+"/"+std::to_string(total)+" PASS; REAL LOCAL SYNTHETIC STDOUT PIPE; NO BRIDGE.\r\n";
 DWORD nw=0;WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),s.data(),DWORD(s.size()),&nw,nullptr);
 return failed||total!=5?1:0;
}
}
