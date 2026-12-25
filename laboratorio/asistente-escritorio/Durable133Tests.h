
#pragma once
namespace durable133 {
using namespace exchangeTest;
using namespace flow13;
template<class F>bool attempt(F fn){try{return fn();}catch(...){return false;}}
inline bool makeFile(std::wstring const& where,std::string_view bytes){
 WinHandle w(CreateFileW(where.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
 if(w.h==INVALID_HANDLE_VALUE)return false;DWORD n{};
 return WriteFile(w.h,bytes.data(),DWORD(bytes.size()),&n,nullptr)&&n==bytes.size()&&FlushFileBuffers(w.h);
}
inline Reply request(Observed& s,telemetry::Trace& t){
 return exchange(s.kind,L"¿Qué ves?",s.nonce,[](){return true;},[](){return true;},[&](auto id){s.registered=id;},[&](){++s.captures;return std::vector<BYTE>{1,2,3};},t,Backend{&s});
}
template<class Emit>void tests(Emit check){
 auto n=std::string(32,'a'),base=Record132::seal("","B1331"+n);
 ObjectID132 object{123,456,789,1,2};auto f=base+Record132::seal(base,"F"+Record132::hexID(object));
 auto intent=f+Record132::seal(f,"S"),full=intent+Record132::seal(intent,"J123abc");
 bool exact=full.size()==Record132::MaxSize;for(size_t cut=0;cut<=full.size();++cut){
  Record132 r{};bool parsed=Record132::parse(std::string_view(full).substr(0,cut),r);
  bool boundary=cut==base.size()||cut==f.size()||cut==intent.size()||cut==full.size();
  exact&=parsed==boundary&&(!parsed||(r.sendIntent==(cut>=intent.size())&&r.id==(cut==full.size()?"123abc":"")));
 }
 check(exact,"R133_all_prefix_cuts_reject_torn_or_keep_uncertainty");
 bool intact=true;for(size_t i=0;i<full.size();++i){auto changed=full;changed[i]=changed[i]=='0'?'1':'0';Record132 r{};intact&=!Record132::parse(changed,r);}
 check(intact,"R133_all_single_byte_mutations_do_not_parse");
 Record132 r{};check(!Record132::parse(base+Record132::seal(base,"J123abc"),r)&&!Record132::parse(base+Record132::seal(base,"S"),r)&&!Record132::parse("B1321"+n,r),"R133_no_ID_before_intent_or_photo_no_legacy_reinterpretation");

 check(attempt([&](){Area a;if(!a.init())return false;Observed s{};s.area=&a;s.nonce=guidNonce();s.kind=Purpose::question;
  auto stage=a.prepare+L"\\Reserva.tmp";if(!makeFile(stage,"B133"))return false;
  telemetry::Trace t;auto rep=request(s,t);return t.blocked&&!rep.error.empty()&&s.sends==0&&s.waits==0&&s.captures==0&&plainFile(GetFileAttributesW(stage.c_str()))&&GetFileAttributesW(a.ticket.c_str())==INVALID_FILE_ATTRIBUTES;
 }),"R133_cut_before_base_publication_remains_private_and_blocks");

 bool diskCuts=true;
 for(auto cut: {size_t(0),base.size()-1,base.size()+1,f.size()-1,f.size()+1,intent.size()-1,intent.size()+1,full.size()-1}){
  diskCuts&=attempt([&](){Area a;if(!a.init())return false;Observed s{};s.area=&a;s.nonce=n;s.kind=Purpose::question;Backend b{&s};
   if(!makeFile(a.ticket,std::string_view(full).substr(0,cut)))return false;
   int prompted=0;auto confirm=[&](Record132 const&){++prompted;return true;};
   telemetry::Trace t;auto rep=request(s,t);
   return discardLateReceipt(b)==11&&discardLateReceipt(b,true,confirm)==11&&prompted==0&&t.blocked&&!rep.error.empty()&&s.sends==0&&s.waits==0&&s.captures==0&&plainFile(GetFileAttributesW(a.ticket.c_str()));
  });
 }
 check(diskCuts,"R133_disk_truncated_records_cannot_recover_or_archive");

 check(attempt([&](){Area a;if(!a.init())return false;Observed s{};s.area=&a;s.nonce=guidNonce();s.kind=Purpose::question;Backend b{&s};auto part=a.prepare+L"\\"+imageName(s.nonce)+L".part";
  {Pending p;b.locate(p);if(!p.create(s.kind,s.nonce)||!makeFile(part,""))return false;}
  telemetry::Trace t;auto rep=request(s,t);auto approve=[](Record132 const&){return true;};
  return discardLateReceipt(b)==20&&discardLateReceipt(b,true,approve)==21&&t.blocked&&!rep.error.empty()&&s.sends==0&&s.waits==0&&s.captures==0&&plainFile(GetFileAttributesW(part.c_str()))&&plainFile(GetFileAttributesW(a.ticket.c_str()))&&labstore::exactEntries(a.active,L"",false);
 }),"R133_private_orphan_before_F_is_not_attributed_or_released");
 check(attempt([&](){Area a;if(!a.init())return false;Observed s{};s.area=&a;s.nonce=guidNonce();s.kind=Purpose::question;Backend b{&s};{
   Pending p;RequestFolder box;b.begin(box,p,s.nonce,[](){return true;});if(!p.create(s.kind,s.nonce))return false;
   bool seen=false;box.save(std::vector<BYTE>{1,2,3},[](){return true;},[&](ObjectID132 photo){seen=labstore::exactEntries(a.active,L"",false)&&labstore::exactEntries(a.prepare,imageName(s.nonce)+L".part",false);return p.identify(photo);});
   if(!seen||!p.rec.photo.valid()||!box.single()||!p.intent())return false;
  }
  telemetry::Trace t;auto rep=request(s,t);
  return discardLateReceipt(b)==20&&t.blocked&&!rep.error.empty()&&s.sends==0&&s.waits==0&&s.captures==0&&plainFile(GetFileAttributesW(a.ticket.c_str()));
 }),"R133_F_before_publish_and_S_without_J_stays_blocked");
 check(attempt([&](){Area a;if(!a.init())return false;Observed s{};s.area=&a;s.nonce=guidNonce();s.kind=Purpose::question;Backend b{&s};{
   Pending p;RequestFolder box;b.begin(box,p,s.nonce,[](){return true;});if(!p.create(s.kind,s.nonce))return false;
   bool failed=false;try{box.save(std::vector<BYTE>{1,2,3},[](){return true;},[](ObjectID132){return false;});}catch(...){failed=true;}
   if(!failed||p.rec.photo.valid()||!labstore::exactEntries(a.active,L"",false))return false;
  }
  WIN32_FILE_ATTRIBUTE_DATA f{};auto part=a.prepare+L"\\"+imageName(s.nonce)+L".part";
  return GetFileAttributesExW(part.c_str(),GetFileExInfoStandard,&f)&&!f.nFileSizeHigh&&!f.nFileSizeLow&&discardLateReceipt(b,true,[](Record132 const&){return true;})==21&&plainFile(GetFileAttributesW(part.c_str()))&&s.sends==0&&s.waits==0;
 }),"R133_F_write_failure_leaves_zero_private_bytes_and_no_publish");
 check(attempt([&](){Area a;if(!a.init())return false;Observed s{};s.area=&a;s.nonce=guidNonce();s.kind=Purpose::question;Backend b{&s};
  auto name=imageName(s.nonce),path=a.active+L"\\"+name;{
   Pending p;RequestFolder box;b.begin(box,p,s.nonce,[](){return true;});if(!p.create(s.kind,s.nonce))return false;
   box.save(std::vector<BYTE>{1,2,3},[](){return true;},[&](auto photo){return p.identify(photo);});
   if(!p.intent())return false;
  }
  WinHandle reader(CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));if(reader.h==INVALID_HANDLE_VALUE)return false;
  auto confirm=[](Record132 const&){return true;};
  if(discardLateReceipt(b,true,confirm)!=23||!plainFile(GetFileAttributesW(path.c_str()))||!plainFile(GetFileAttributesW(a.ticket.c_str())))return false;
  reader.close();return discardLateReceipt(b,true,confirm)==0&&plainFile(GetFileAttributesW((a.archive+L"\\"+name).c_str()))&&a.end()&&s.sends==0&&s.waits==0;
 }),"R133_known_reader_sharing_conflict_preserves_until_explicit_retry");
 check(attempt([&](){Area a;if(!a.init())return false;Observed s{};s.area=&a;s.nonce=guidNonce();s.kind=Purpose::question;Backend b{&s};{
   Pending p;RequestFolder box;b.begin(box,p,s.nonce,[](){return true;});if(!p.create(s.kind,s.nonce))return false;
   box.save(std::vector<BYTE>{1,2,3},[](){return true;},[&](auto photo){return p.identify(photo);});
   if(!p.intent()||!p.registerID(s.id)||!box.preserve(p.rec.photo,p.archive))return false;
  }
  s.recovery=true;return discardLateReceipt(b)==0&&s.sends==0&&s.waits==1&&a.end();
 }),"R133_archived_image_identity_allows_exact_late_discard_only");
}
}
