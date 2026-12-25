#pragma once
namespace own133{
struct SimWmi{ULONGLONG elapsed=0;size_t k=0;std::vector<LONG> slices;struct Row{HRESULT hr;ULONG n;bool object;DWORD pid;ULONGLONG ms;};std::vector<Row> v;
 bool drive(calc11::Diag& d){return calc11::enumerate133(d,[&](){return elapsed;},[&](LONG slice,ULONG& n,bool& obj,DWORD& pid)->HRESULT{
  slices.push_back(slice);if(k>=v.size())return E_UNEXPECTED;auto row=v[k++];elapsed+=row.ms;n=row.n;obj=row.object;pid=row.pid;return row.hr;});}
};
inline bool makeDir(std::wstring const& p){return CreateDirectoryW(p.c_str(),nullptr)!=0;}
inline bool newEmpty(std::wstring const& p){WinHandle h(CreateFileW(p.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr));return h.h!=INVALID_HANDLE_VALUE;}
struct Tree{
 std::wstring root;
 bool init(bool marker=true,bool layout=true){wchar_t temp[MAX_PATH+1]{};DWORD n=GetTempPathW(MAX_PATH,temp);if(!n||n>=MAX_PATH)return false;root=std::wstring(temp)+L"BlueSalamancaLabFixture-"+wide(guidNonce());if(!makeDir(root))return false;
  for(const auto* dir:{L"BridgeLab",L"Preparacion",L"Evidencia",L"Trazas"})if(!makeDir(root+L"\\"+dir))return false;
  if(layout&&!makeDir(root+L"\\BridgeLab\\Actual"))return false;
  for(const auto* file:{L"BlueSalamanca.exe",L"Sesion.lock",L"ControlDeUso.lock"})if(!newEmpty(root+L"\\"+file))return false;
  return !marker||newEmpty(root+L"\\BlueSalamancaLab.v1");
 }
};

template<class F>void tests(F check){
 using W=SimWmi::Row;W none{WBEM_S_TIMEDOUT,0,false,0,400},row{S_OK,1,true,17,10},end{WBEM_S_FALSE,0,false,0,9};
 {SimWmi s;s.v={none,row,end};calc11::Diag d;check(s.drive(d)&&d.processes==1&&d.ids[0]==17&&s.k==3,"W133_transient_empty_timeout_then_one_row_and_end");}
 {SimWmi s;s.v={none,none,none,none,none};calc11::Diag d;check(!s.drive(d)&&d.hr==HRESULT_FROM_WIN32(ERROR_TIMEOUT)&&s.k==5,"W133_exhaustion_five_slices_no_selection");}
 {SimWmi s;s.v={{WBEM_S_TIMEDOUT,0,false,0,1875},end};calc11::Diag d;check(s.drive(d)&&s.slices.size()==2&&s.slices[1]==125,"W133_last_slice_capped_by_remaining_budget");}
 {SimWmi s;s.v={{WBEM_S_TIMEDOUT,1,true,17,50}};calc11::Diag d;check(!s.drive(d)&&d.processes==0,"W133_ambiguous_timeout_with_payload_rejected");}
 {SimWmi s;s.v={{E_ACCESSDENIED,0,false,0,1}};calc11::Diag d;check(!s.drive(d)&&d.hr==E_ACCESSDENIED&&s.k==1,"W133_hard_error_never_retried");}
 {SimWmi s;s.v={{S_OK,1,true,17,2001}};calc11::Diag d;check(!s.drive(d)&&!d.processes&&d.hr==HRESULT_FROM_WIN32(ERROR_TIMEOUT),"W133_late_result_not_selected");}
 {SimWmi s;s.v={row,row,end};calc11::Diag d;check(!s.drive(d)&&d.state==calc11::Scan::badRow,"W133_duplicate_rows_still_block");}
 {telemetry::Trace t{};t.local=std::string(32,'e');t.mode="lienzo";t.click=100;t.confirm=190;t.verified=210;
 for(auto const& a:{std::pair{telemetry::DrawEffect::complete,"verificado_completo"},std::pair{telemetry::DrawEffect::partial,"verificado_parcial"},std::pair{telemetry::DrawEffect::unchanged,"sin_cambio"},std::pair{telemetry::DrawEffect::uncertain,"incierto"}}){
  t.drawEffect=a.first;auto c=telemetry::csv(t,1000,true);check(c.find(std::string(",lienzo,")+a.second+",")!=c.npos&&c.find("90.000,110.000")!=c.npos,(std::string("T133_canvas_")+a.second).c_str());}
 t.verified=0;t.drawEffect=telemetry::DrawEffect::complete;check(telemetry::csv(t,1000,true).find(",lienzo,incierto,")!=std::string::npos,"T133_no_verified_timestamp_never_complete");}
 using R=legacy133::Reason;
 try{
  check(labstore::localShape(L"C:\\Example\\Lab")&&!labstore::localShape(L"C:relative")&&!labstore::localShape(L"\\\\host\\share\\Lab")&&!labstore::localShape(L"C:\\Example\\..\\Lab")&&!labstore::localShape(L"C:\\Example\\Lab ")&&!labstore::localShape(L"C:\\Example\\Lab."),"LP01_local_path_shape_rejects_relative_unc_alias");
  Tree a;bool ok=a.init();legacy133::Guard g;
  check(ok&&g.acquire(a.root)==R::ok&&g.still(),"LP02_exact_fresh_portable_layout");
  check(ok&&newEmpty(a.root+L"\\Pendiente.bs133")&&g.still(),"LP03_own_pending_recognized_not_opened_by_layout_gate");
  check(ok&&newEmpty(a.root+L"\\Preparacion\\Reserva.tmp")&&g.still(),"LP04_incident_layout_can_enter_recovery_not_proof_of_safe_send");
  {WinHandle own(CreateFileW((a.root+L"\\Sesion.lock").c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
   WinHandle second(CreateFileW((a.root+L"\\Sesion.lock").c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
   check(own.h!=INVALID_HANDLE_VALUE&&second.h==INVALID_HANDLE_VALUE&&GetLastError()==ERROR_SHARING_VIOLATION,"LP05_same_deployment_session_exclusion");}
  {WinHandle own(CreateFileW((a.root+L"\\ControlDeUso.lock").c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
   WinHandle second(CreateFileW((a.root+L"\\ControlDeUso.lock").c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
   check(own.h!=INVALID_HANDLE_VALUE&&second.h==INVALID_HANDLE_VALUE&&GetLastError()==ERROR_SHARING_VIOLATION,"LP06_same_deployment_worker_exclusion");}
  auto stray=a.root+L"\\unexpected.txt";check(ok&&newEmpty(stray)&&!g.still()&&plainFile(GetFileAttributesW(stray.c_str())),"LP07_late_unknown_root_file_blocks");
  Tree b;bool ib=b.init(false);legacy133::Guard noMarker;check(ib&&noMarker.acquire(b.root)==R::layout,"LP08_source_or_uninitialized_marker_missing_blocks");
  Tree c;bool ic=c.init(true,false);legacy133::Guard noLab;check(ic&&noLab.acquire(c.root)==R::layout,"LP09_incomplete_lab_shape_blocks");
  Tree d;bool id=d.init();auto previous=d.root+L"\\Pendiente.bs132";legacy133::Guard legacy;
  check(id&&newEmpty(previous)&&legacy.acquire(d.root)==R::layout&&plainFile(GetFileAttributesW(previous.c_str())),"LP10_foreign_format_receipt_never_migrated");
  Tree e;bool ie=e.init();auto git=e.root+L"\\.git";legacy133::Guard repo;
  check(ie&&makeDir(git)&&repo.acquire(e.root)==R::layout&&ordinaryDir(GetFileAttributesW(git.c_str())),"LP11_checkout_root_marker_rejected_no_git_content_read");
  Tree f;bool iff=f.init();auto extra=f.root+L"\\BridgeLab\\other";legacy133::Guard mixed;check(iff&&makeDir(extra)&&mixed.acquire(f.root)==R::layout,"LP12_mixed_shared_area_disallowed");
  Tree h;bool ih=h.init();auto receipt=h.root+L"\\Pendiente.bs133";legacy133::Guard wrongKind;check(ih&&makeDir(receipt)&&wrongKind.acquire(h.root)==R::layout,"LP13_pending_directory_not_valid_file");
  legacy133::Guard absent;check(absent.acquire(h.root+L"\\missing")==R::location,"LP14_missing_runtime_path_fails_closed");
 }catch(...){check(false,"LP_fixture_failure");}

}
}
