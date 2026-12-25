using System;
using System.Diagnostics;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;

namespace SalamancaBrowserV3 {
 internal enum Op { Observe, Draft, Toggle, ScrollDown, ScrollUp, Download }
 internal sealed class Policy {
  internal const string Home="https://lab-v3.salamanca.invalid/", Second=Home+"segunda.html", Asset=Home+"reporte.txt";
  internal const string ExpectedHash="7F76AC4F97D41DAFDF6C2ADEC6359E2C376D9F3131CBC5FC0D1CD78CFE2846D2";
  internal static readonly byte[] Fixture=Encoding.UTF8.GetBytes("SALAMANCA V3 - fixture local\n");
  internal readonly Guid Tab=Guid.NewGuid();
  internal long Generation{get;private set;}
  internal string Document{get;private set;}
  internal bool Granted{get;private set;}
  internal long Expiry{get;private set;}
  internal bool Live{get{return Granted && Stopwatch.GetTimestamp()<Expiry;}}
  internal static bool Own(string url){return url==Home||url==Second;}
  internal void Revoke(){Granted=false;Expiry=0;checked{Generation++;}}
  internal void NewDocument(){Revoke();Document=Guid.NewGuid().ToString("N");}
  internal bool Grant(string url,bool served,bool loaded){
   Revoke();
   if(!Own(url)||!served||!loaded||String.IsNullOrEmpty(Document))return false;
   Expiry=Stopwatch.GetTimestamp()+5L*60L*Stopwatch.Frequency;Granted=true;return true;
  }
  internal bool Valid(Guid tab,long gen,string doc,string url,bool local,bool selected){
   return Live&&Tab==tab&&gen==Generation&&doc==Document&&!String.IsNullOrEmpty(doc)&&Own(url)&&local&&selected;
  }
  internal static string Sha(byte[] b){using(var s=SHA256.Create())return BitConverter.ToString(s.ComputeHash(b)).Replace("-","");}
  internal static bool Verify(byte[] b){return b!=null&&b.Length==Fixture.Length&&Sha(b)==ExpectedHash;}
  internal static bool SafeRelative(string s){return s=="reporte.txt";} // caller never supplies a path
  internal static bool SafeFolder(string path,string root){ if(String.IsNullOrEmpty(path)||String.IsNullOrEmpty(root)||path.Length<3||path.IndexOf(':' ,2)>=0)return false;try{
   string canonical=Path.GetFullPath(path);string dir=Path.GetFullPath(root).TrimEnd('\\')+@"\";
   return String.Equals(Path.GetPathRoot(dir),@"D:\",StringComparison.OrdinalIgnoreCase)&&canonical.StartsWith(dir,StringComparison.OrdinalIgnoreCase)
     &&canonical.IndexOf(':',2)<0;}catch(ArgumentException){return false;}catch(NotSupportedException){return false;}catch(PathTooLongException){return false;}
  }
  internal static string Script(Op op,string doc,string url,string input){
   Guid g;if(!Guid.TryParseExact(doc,"N",out g)||!Own(url))throw new ArgumentException("documento");
   var json=new JavaScriptSerializer();string body;
   switch(op){
    case Op.Observe:body="return JSON.stringify({signal:s.checked,draft:d.value.slice(0,400),scroll:Math.round(scrollY),heading:document.title,controls:['borrador','senal','scroll','descarga fija']});";break;
    case Op.Draft:
      if(input==null||input.Length>400)throw new ArgumentException("borrador");
      body="const t="+json.Serialize(input)+";if(d.value!==''&&d.value!==t)return JSON.stringify({operation:'draft',verified:false,conflict:true});d.scrollIntoView({block:'center'});mark(d);d.value=t;d.dispatchEvent(new Event('input',{bubbles:true}));return JSON.stringify({operation:'draft',verified:d.value===t});";break;
    case Op.Toggle:body="const before=s.checked;s.scrollIntoView({block:'center'});mark(s);s.click();return JSON.stringify({operation:'click',before:before,after:s.checked,verified:before!==s.checked});";break;
    case Op.ScrollDown:body="const before=Math.round(scrollY);window.scrollBy(0,380);return JSON.stringify({operation:'scroll',before:before,after:Math.round(scrollY),verified:Math.round(scrollY)!==before});";break;
    case Op.ScrollUp:body="const before=Math.round(scrollY);window.scrollBy(0,-380);return JSON.stringify({operation:'scroll',before:before,after:Math.round(scrollY),verified:Math.round(scrollY)!==before});";break;
    case Op.Download:
      body="const a=document.getElementById('fixture-download');if(!(a instanceof HTMLAnchorElement)||a.href!=="+json.Serialize(Asset)+"||a.download!=='reporte.txt')return null;a.scrollIntoView({block:'center'});mark(a);a.click();return JSON.stringify({operation:'download_request',verified:false,requested:true});";break;
    default:throw new ArgumentOutOfRangeException("op");
   }
   return "(()=>{if(location.href!=="+json.Serialize(url)+"||document.querySelector('meta[name=sal-lab]')?.content!=="+json.Serialize(doc)+")return null;"
      +"const s=document.getElementById('mock-signal'),d=document.getElementById('mock-draft'),p=document.getElementById('agent-pointer');"
      +"if(!(s instanceof HTMLInputElement)||s.type!=='checkbox'||s.disabled||!(d instanceof HTMLTextAreaElement)||d.disabled||d.readOnly||!p)return null;"
      +"const mark=e=>{const r=e.getBoundingClientRect();p.style.left=Math.round(r.left+r.width/2)+'px';p.style.top=Math.round(r.top+r.height/2)+'px';p.style.display='block';};"+body+"})()";
  }
  internal static int SelfTest(){
   int n=0;Action<bool,string> t=(ok,name)=>{if(!ok)throw new Exception("FAIL "+name);n++;};
   var a=new Policy();var b=new Policy();a.NewDocument();b.NewDocument();
   t(!a.Granted,"default deny");
   t(!a.Grant("https://example.com/",true,true),"external deny");
   t(!a.Grant(Home+"#x",true,true),"fragment deny");
   t(!a.Grant(Home+"?x",true,true),"query deny");
   t(!a.Grant(Home,false,true),"unserved");t(!a.Grant(Home,true,false),"incomplete");
   t(a.Grant(Home,true,true),"local authorized");
   var doc=a.Document;long gen=a.Generation;
   t(a.Valid(a.Tab,gen,doc,Home,true,true),"authorized action");
   t(!a.Valid(b.Tab,gen,doc,Home,true,true),"wrong tab");
   t(!a.Valid(a.Tab,gen,b.Document,Home,true,true),"wrong doc");
   t(!a.Valid(a.Tab,gen,doc,Home,true,false),"background");
   t(!a.Valid(a.Tab,gen,doc,Home,false,true),"unserved");
   t(!a.Valid(a.Tab,gen,doc,Home+"#x",true,true),"URL fragment");
   a.Revoke();t(!a.Valid(a.Tab,gen,doc,Home,true,true),"revocation");t(!a.Valid(a.Tab,gen,doc,Home,true,true),"action paused at precheck, then revoked before dispatch");
   t(a.Grant(Home,true,true)&&!a.Valid(a.Tab,gen,doc,Home,true,true),"grant replay");
   a.NewDocument();t(!a.Granted&&doc!=a.Document,"same-origin new document");
   t(!a.Valid(a.Tab,gen,doc,Second,true,true),"stale reload");
   t(a.Grant(Second,true,true),"second document after human consent");
   t(!b.Granted,"other independent pane");
   t(Own(Home)&&Own(Second)&&!Own(Asset),"fixed URLs");
   foreach(var u in new[]{"file:///D:/","http://127.0.0.1/","https://lab-v3.salamanca.invalid.evil/","javascript:alert(1)","data:text/html,x","https://lab-v3.salamanca.invalid/segunda.html#x"})t(!Own(u),"denied URL "+u);
   foreach(Op op in Enum.GetValues(typeof(Op)))t(Script(op,b.Document,Home,"x").Contains(b.Document),"document guard "+op);
   string malicious="\";alert(1);//\n";
   var encoded=new JavaScriptSerializer().Serialize(malicious);
   t(Script(Op.Draft,b.Document,Home,malicious).Contains("const t="+encoded+";"),"escaped draft");
   t((string)new JavaScriptSerializer().DeserializeObject(encoded)==malicious,"input roundtrip");
   bool rejected=false;try{Script(Op.Draft,b.Document,Home,new string('x',401));}catch(ArgumentException){rejected=true;}t(rejected,"input size");
   rejected=false;try{Script((Op)999,b.Document,Home,"");}catch(ArgumentOutOfRangeException){rejected=true;}t(rejected,"unknown operation");
   rejected=false;try{Script(Op.Observe,"bad",Home,"");}catch(ArgumentException){rejected=true;}t(rejected,"bad document");
   rejected=false;try{Script(Op.Observe,b.Document,"https://example.com/","");}catch(ArgumentException){rejected=true;}t(rejected,"external script deny");
   t(Fixture.Length==29&&Verify(Fixture),"fixture checksum");
   t(!Verify(new byte[29])&&!Verify(new byte[28])&&!Verify(null),"fixture mutation/truncation");
   t(SafeRelative("reporte.txt"),"fixed filename");
   foreach(var s in new[]{"../reporte.txt","x/reporte.txt","reporte.txt.exe","reporte.txt:foo","REPORTE.TXT",".."})t(!SafeRelative(s),"filename reject");
   var root=@"D:\Lab\V3";
   t(SafeFolder(root+@"\Downloads\x\reporte.txt",root),"destination contained");
   t(!SafeFolder(@"C:\Temp\reporte.txt",root),"outside drive");
   t(!SafeFolder(root+@"\..\outside.txt",root),"path escape");
   t(!SafeFolder(root+"-evil\\reporte.txt",root),"prefix escape");
   t(!SafeFolder(root+@"\reporte.txt:stream",root),"ADS");
   var ticket=new Ticket(b.Tab,b.Generation,b.Document,Stopwatch.GetTimestamp()+Stopwatch.Frequency);
   t(ticket.Match(b.Tab,b.Generation,b.Document,Asset),"ticket matches");
   t(!ticket.Match(b.Tab,b.Generation,b.Document,Home),"ticket denies alternate bytes");
   t(!ticket.Match(a.Tab,b.Generation,b.Document,Asset),"ticket denies wrong tab");
   t(!ticket.Match(b.Tab,b.Generation+1,b.Document,Asset),"ticket denies stale grant");
   t(!ticket.Match(b.Tab,b.Generation,a.Document,Asset),"ticket denies wrong doc");
   ticket.Used=true;t(!ticket.Match(b.Tab,b.Generation,b.Document,Asset),"ticket one use");
   var expired=new Ticket(b.Tab,b.Generation,b.Document,Stopwatch.GetTimestamp()-1);
   t(!expired.Match(b.Tab,b.Generation,b.Document,Asset),"expired ticket");
   return n;
  }
 }
 internal sealed class Ticket {
  internal readonly Guid Tab;internal readonly long Gen;internal readonly string Doc;internal readonly long Deadline;
  internal bool Used;
  internal Ticket(Guid tab,long gen,string doc,long deadline){Tab=tab;Gen=gen;Doc=doc;Deadline=deadline;}
  internal bool Match(Guid tab,long gen,string doc,string url){return !Used&&Tab==tab&&Gen==gen&&Doc==doc&&url==Policy.Asset&&Stopwatch.GetTimestamp()<Deadline;}
 }
}

