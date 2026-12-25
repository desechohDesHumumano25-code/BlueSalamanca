#pragma once
struct Record132{
 Purpose purpose{};std::string nonce,id;ObjectID132 photo{};bool sendIntent{};
 static constexpr size_t BaseSize=53,PhotoSize=57,IntentSize=17,JobSize=23,MaxSize=150;
 static std::string hexID(ObjectID132 v){
  char b[41]{};sprintf_s(b,"%08lx%08lx%08lx%08lx%08lx",v.volume,v.high,v.low,v.bornHigh,v.bornLow);return b;
 }
 static bool readHex(std::string_view v,ObjectID132& o){
  if(!asciiHex(v,40))return false;DWORD f[5]{};
  for(int i=0;i<40;i++){char c=v[i];f[i/8]=(f[i/8]<<4)+(c>='a'?c-'a'+10:c-'0');}
  o={f[0],f[1],f[2],f[3],f[4]};return o.valid();
 }
 // FNV-1a over whole preceding wire and this payload, solely a torn-write
 // checksum, not authentication against modification by another process.
 static std::string seal(std::string_view prefix,std::string_view payload){
  uint64_t h=14695981039346656037ull;auto add=[&](auto data){for(unsigned char c:data){h^=c;h*=1099511628211ull;}};
  add(prefix);add(payload);char hash[17]{};sprintf_s(hash,"%016llx",static_cast<unsigned long long>(h));return std::string(payload)+hash;
 }
 static bool parse(std::string_view s,Record132& out){
  if(s.size()<BaseSize||s.size()>MaxSize||!s.starts_with("B133")||s[4]<'0'||s[4]>'5'||!asciiHex(s.substr(5,32),32))return false;
  size_t pos=0;auto take=[&](size_t len){
   if(s.size()-pos<len+16)return false;
   auto expected=seal(s.substr(0,pos),s.substr(pos,len));
   if(s.substr(pos,len+16)!=expected)return false;pos+=len+16;return true;
  };
  Record132 r;r.purpose=Purpose(s[4]-'0');r.nonce=std::string(s.substr(5,32));
  if(!take(37))return false;
  if(pos<s.size()&&s[pos]=='F'){
   if(r.purpose==Purpose::launch||s.size()-pos<PhotoSize||!readHex(s.substr(pos+1,40),r.photo)||!take(41))return false;
  }
  if(pos<s.size()&&s[pos]=='S'){
   if((r.purpose!=Purpose::launch&&!r.photo.valid())||!take(1))return false;r.sendIntent=true;
  }
  if(pos<s.size()&&s[pos]=='J'){
   if(!r.sendIntent||s.size()-pos<JobSize||!asciiHex(s.substr(pos+1,6),6))return false;r.id=s.substr(pos+1,6);if(!take(7))return false;
  }
  if(pos!=s.size())return false;out=std::move(r);return true;
 }
};
struct Pending{
 WinHandle file,evidencePin,preparePin;Record132 rec;std::string wire;
 std::wstring location=exeDir()+L"Pendiente.bs133",archive=exeDir()+L"Evidencia",prepare=exeDir()+L"Preparacion";
 bool available()const{return GetFileAttributesW(location.c_str())==INVALID_FILE_ATTRIBUTES&&GetLastError()==ERROR_FILE_NOT_FOUND;}
 bool readWire(std::string& raw){
  BY_HANDLE_FILE_INFORMATION a{};if(!labstore::plainIdentity(file.h,a)||a.nFileSizeHigh||a.nFileSizeLow<Record132::BaseSize||a.nFileSizeLow>Record132::MaxSize)return false;
  LARGE_INTEGER zero{};if(!SetFilePointerEx(file.h,zero,nullptr,FILE_BEGIN))return false;
  char b[Record132::MaxSize]{};DWORD n{};if(!ReadFile(file.h,b,a.nFileSizeLow,&n,nullptr)||n!=a.nFileSizeLow)return false;
  raw.assign(b,n);return true;
 }
 bool append(std::string const& payload){
  auto framed=Record132::seal(wire,payload),next=wire+framed;Record132 candidate{};
  if(!Record132::parse(next,candidate))return false;
  LARGE_INTEGER zero{};if(!SetFilePointerEx(file.h,zero,nullptr,FILE_END))return false;
  DWORD n{};if(!WriteFile(file.h,framed.data(),DWORD(framed.size()),&n,nullptr)||n!=framed.size()||!FlushFileBuffers(file.h))return false;
  std::string actual;if(!readWire(actual)||actual!=next)return false;wire=std::move(next);rec=std::move(candidate);return true;
 }
 bool create(Purpose p,std::string const& n){
  if(!asciiHex(n,32)||unsigned(p)>5||!available())return false;
  RequestFolder::pinDir(evidencePin,archive);RequestFolder::pinDir(preparePin,prepare);
  if(!labstore::exactEntries(prepare,L"",false))return false;
  auto tmp=prepare+L"\\Reserva.tmp";
  file.h=CreateFileW(tmp.c_str(),GENERIC_READ|GENERIC_WRITE|DELETE|FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,CREATE_NEW,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_WRITE_THROUGH,nullptr);
  BY_HANDLE_FILE_INFORMATION a{};if(!labstore::plainIdentity(file.h,a))return false;
  if(!append("B133"+std::to_string(unsigned(p))+n))return false;
  if(!labstore::sameFileAt(file.h,tmp)||!labstore::exactEntries(prepare,L"Reserva.tmp",false)||!labstore::renameExclusive(file.h,location)||!labstore::sameFileAt(file.h,location))return false;
  // A cut before the rename leaves private untrusted evidence, NOT a
  // partially published lock. A nonempty preparacion blocks future sends.
  return labstore::exactEntries(prepare,L"",false);
 }
 bool identify(ObjectID132 id){return id.valid()&&rec.purpose!=Purpose::launch&&!rec.photo.valid()&&!rec.sendIntent&&append("F"+Record132::hexID(id));}
 bool intent(){return !rec.sendIntent&&(rec.purpose==Purpose::launch||rec.photo.valid())&&append("S");}
 bool registerID(std::string const& id){return rec.sendIntent&&asciiHex(id,6)&&rec.id.empty()&&append("J"+id);}
 bool load(){
  RequestFolder::pinDir(evidencePin,archive);RequestFolder::pinDir(preparePin,prepare);
  file.h=CreateFileW(location.c_str(),GENERIC_READ|DELETE|FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
  return readWire(wire)&&Record132::parse(wire,rec);
 }
 bool archiveTicket(bool abandoned){
  std::string actual;
  if(!asciiHex(rec.nonce,32)||!labstore::sameFileAt(file.h,location)||!readWire(actual)||actual!=wire||!labstore::exactEntries(prepare,L"",false))return false;
  auto dst=archive+L"\\Recibo-"+wide(rec.nonce)+(abandoned?L"-abandonado.bs133":L"-finalizado.bs133");
  if(!labstore::renameExclusive(file.h,dst)||!labstore::sameFileAt(file.h,dst))return false;
  file.close();return available();
 }
};
// This checks the trusted local CLI envelope, not a line in the reply body. It does NOT validate the proposal.
struct Terminal132{bool linked{};int value{-1};char unit{};};
inline Terminal132 terminalHeader132(std::string_view text,std::string const& id,std::string const& cwd,DWORD status){
 if(status||!asciiHex(id,6)||cwd.empty()||text.size()>16384||!report133::oneEnvelope(text))return{};
 auto lf=text.find('\n');if(lf==text.npos)return{};auto head=text.substr(0,lf);if(head.ends_with('\r'))head.remove_suffix(1);
 auto begin="== Task "+id+" done in ",end=" ("+cwd+")";
 if(!head.starts_with(begin)||!head.ends_with(end)||head.size()<=begin.size()+end.size())return{};
 auto a=head.substr(begin.size(),head.size()-begin.size()-end.size());char unit{};
 if(a.ends_with(" s")){unit='s';a.remove_suffix(2);}else if(a.ends_with(" min")){unit='m';a.remove_suffix(4);}else return{};
 if(a.empty()||a.size()>5)return{};int value=0;for(char c:a){if(c<'0'||c>'9')return{};value=value*10+c-'0';}return {true,value,unit};
}
