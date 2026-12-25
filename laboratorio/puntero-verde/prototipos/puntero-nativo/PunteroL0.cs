using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows.Forms;
using System.Diagnostics;
using System.Globalization;

namespace SalamancaL0 {
  enum Act { Toggle, Increment, Draft }

  sealed class Grant {
    public string Target, Token;
    public long Generation, ExpiresTicks;
  }
  sealed class Request {
    public string Target, Token, Id, Text;
    public long Generation, ExpectedRevision;
    public Act Kind;
    // Permission credentials deliberately excluded; immutable logical payload includes revision.
    public string Fingerprint(){return Kind.ToString()+"|"+ExpectedRevision.ToString(CultureInfo.InvariantCulture)+"|"+(Text??"");}
  }
  sealed class Result {
    public readonly string Status;
    public readonly bool Effect;
    public Result(string status,bool effect=false){Status=status;Effect=effect;}
  }
  sealed class Seen {
    public readonly string Fingerprint, Status;
    public Seen(string fingerprint,string status){Fingerprint=fingerprint;Status=status;}
  }
  sealed class Target {
    public readonly string Nonce=Guid.NewGuid().ToString("N");
    public readonly bool Cooperative;
    public bool Signal {get;private set;}
    public int Count {get;private set;}
    public string Draft {get;private set;}
    public long Revision {get;private set;}
    public int Effects {get;private set;}
    public Act Last {get;private set;}
    public bool HasLast {get;private set;}
    public bool HumanDraft {get;private set;}
    readonly Func<long> monotonic;
    readonly long frequency;
    long generation,lastTicks;
    bool observedClock;
    Grant current;
    // Keep the terminal ledger for the entire target incarnation, across revoke/authorize.
    // Never evict an ID to make space. Exhaustion is denied; replace the test fixture
    // with a new instance (different nonce) before another synthetic run.
    readonly Dictionary<string,Seen> seen=new Dictionary<string,Seen>(StringComparer.Ordinal);
    public Target(bool cooperative):this(cooperative,Stopwatch.GetTimestamp,Stopwatch.Frequency){}
    internal Target(bool cooperative,Func<long> clock,long hz){
      if(clock==null||hz<=0)throw new ArgumentException("clock");
      Cooperative=cooperative;Draft="";monotonic=clock;frequency=hz;
    }
    bool Now(out long ticks){
      ticks=monotonic();
      if(observedClock&&ticks<lastTicks)return false;
      lastTicks=ticks;observedClock=true;return ticks>=0;
    }
    public Grant Authorize(TimeSpan ttl){
      if(!Cooperative||ttl<=TimeSpan.Zero||ttl>TimeSpan.FromMinutes(5))return null;
      long now;
      if(!Now(out now)){Revoke();return null;}
      long duration=(long)Math.Ceiling(ttl.TotalSeconds*frequency);
      if(duration<=0||now>long.MaxValue-duration){Revoke();return null;}
      generation++;HasLast=false;
      current=new Grant{Target=Nonce,Token=Guid.NewGuid().ToString("N"),Generation=generation,ExpiresTicks=now+duration};
      return new Grant{Target=current.Target,Token=current.Token,Generation=current.Generation,ExpiresTicks=current.ExpiresTicks};
    }
    public void Revoke(){generation++;current=null;HasLast=false;}
    public bool Authorized(){
      long now;
      return current!=null&&Now(out now)&&now<current.ExpiresTicks;
    }
    public int SeenCount {get{return seen.Count;}}
    public void ManualDraft(string text){Draft=text??"";HumanDraft=Draft.Length>0;Revision++;}
    public void ManualToggle(){Signal=!Signal;Revision++;}
    public void ManualIncrement(){Count++;Revision++;}
    public Result Apply(Request r){
      if(!Cooperative||r==null||r.Target!=Nonce)return new Result("denied_target");
      if(!Authorized()){if(current!=null)Revoke();return new Result("denied_inactive");}
      if(r.Generation!=current.Generation||r.Token!=current.Token)return new Result("denied_identity");
      if(String.IsNullOrEmpty(r.Id)||r.Id.Length>64)return new Result("denied_id");
      if(!Enum.IsDefined(typeof(Act),r.Kind))return new Result("denied_kind");
      Seen prior;
      if(seen.TryGetValue(r.Id,out prior))return new Result(prior.Fingerprint==r.Fingerprint()?"duplicate_"+prior.Status:"denied_id_conflict");
      if(seen.Count>=2000)return new Result("denied_capacity");
      string status="confirmed";
      if(r.Kind==Act.Draft&&(r.Text??"").Length>160)status="denied_length";
      else if(r.ExpectedRevision!=Revision)status=r.Kind==Act.Draft?"denied_draft_conflict":"denied_revision";
      else if(r.Kind==Act.Draft&&HumanDraft)status="denied_draft_conflict";
      else if(r.Kind!=Act.Draft&&!String.IsNullOrEmpty(r.Text))status="denied_payload";
      if(status=="confirmed"){
        if(r.Kind==Act.Toggle)Signal=!Signal;
        else if(r.Kind==Act.Increment)Count++;
        else {Draft=r.Text??"";HumanDraft=false;}
        Revision++;Effects++;Last=r.Kind;HasLast=true;
      }
      // Store terminal outcomes, even valid-schema rejections; this bounds memory
      // and ensures denied logical IDs cannot later be reinterpreted as new work.
      seen.Add(r.Id,new Seen(r.Fingerprint(),status));
      return new Result(status,status=="confirmed");
    }
  }
  static class VerdictLogic {
    public static string Effects(bool complete,bool violation,bool exact){
      return violation?"FAIL":!complete?"INCONCLUSO":exact?"PASS":"FAIL";
    }
    public static string Probe(bool ran,bool safe){return !ran?"NOT_RUN":safe?"PASS":"FAIL";}
    public static string Coverage(SamplerSnapshot snapshot){
      if(snapshot==null||!snapshot.Joined)return "INCONCLUSO";
      if(snapshot.MaxGapMs>10.0)return "FAIL";
      return snapshot.Reliable?"PASS_MUESTREO":"INCONCLUSO";
    }
    public static string FocusCondition(bool dispatchTransition,bool observed){
      // Failure is a violated experimental condition, not proof of who caused it.
      if(dispatchTransition)return "FAIL";
      return observed?"INCONCLUSO":"INCONCLUSO";
    }
    public static string Interference(bool reliable,bool calibrated,bool transition){
      // Deliberately never claims PASS until independent reference calibration and
      // event alignment have been implemented and run. Physical movement is not attributed.
      return "INCONCLUSO";
    }
    public static bool CalibrationAdmission(bool completed,SamplerSnapshot snap,bool fixtureValid){
      return completed&&fixtureValid&&snap!=null&&snap.Joined&&snap.TimerReady&&snap.Reliable&&snap.Samples>=2&&snap.Missing==0&&snap.Errors==0&&snap.NativeError==0&&snap.MaxGapMs>=0&&snap.MaxGapMs<=10.0&&snap.FocusTransitions>0&&snap.CursorTransitions>0;
    }
    public static bool Preflight(bool humanOwned,bool grantOk,bool focusA,bool healthy,int remaining){
      return !humanOwned&&grantOk&&focusA&&healthy&&remaining>=300;
    }
  }
    static class PlatformVersion {
    [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)] struct Version {
      public int Size,Major,Minor,Build,Platform;
      [MarshalAs(UnmanagedType.ByValTStr,SizeConst=128)] public string ServicePack;
    }
    [DllImport("ntdll.dll")] static extern int RtlGetVersion(ref Version v);
    public static string Actual() {
      Version v=new Version();v.Size=Marshal.SizeOf(typeof(Version));
      try{if(RtlGetVersion(ref v)==0)return v.Major+"."+v.Minor+"."+v.Build;}catch(EntryPointNotFoundException){}
      return "unknown";
    }
  }

  sealed class Evidence : IDisposable {
    StreamWriter events,verdicts;
    readonly string runId,manifest,eventsPath,provisionalPath,finalPath,manifestPath;
    readonly Action<string> inject;
    readonly List<string> expectedEvents=new List<string>();
    readonly List<string> expectedVerdicts=new List<string>();
    long sequence;
    readonly Dictionary<string,long> sourceSeq=new Dictionary<string,long>();
    bool sealedEvidence;
    public bool Fault {get;private set;}
    public bool Published {get;private set;}
    public string FaultStage {get;private set;}
    public int Dropped {get;private set;}
    public readonly string PathName;
    public Evidence(string type):this(type,null){}
    internal Evidence(string type,Action<string> faultInjection){
      inject=faultInjection;
      runId=Guid.NewGuid().ToString("N");
      PathName=Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"Runs",type+"-"+runId);
      Directory.CreateDirectory(PathName);
      eventsPath=Path.Combine(PathName,"events.jsonl");
      provisionalPath=Path.Combine(PathName,"verdicts.provisional.csv");
      finalPath=Path.Combine(PathName,"verdicts.csv");
      manifestPath=Path.Combine(PathName,"manifest.json");
      manifest="{\"laboratory\":\"SalamancaPunteroL0_3\",\"version\":\"1.3\",\"timer_target_ms\":2,\"gap_max_ms\":10,\"type\":"+J(type)+",\"run_id\":"+J(runId)+",\"utc\":"+J(DateTime.UtcNow.ToString("o"))+",\"os_build\":"+J(PlatformVersion.Actual())+",\"clr\":"+J(Environment.Version.ToString())+",\"qpc_frequency\":"+Stopwatch.Frequency+",\"measurement\":\"own fixtures only; independent journal calibration pending\",\"verdict_validity\":\"verdicts.csv exists only after finalization; provisional never valid\"}";
      try{
        events=OpenWriter(eventsPath);verdicts=OpenWriter(provisionalPath);
        Record(verdicts,expectedVerdicts,"test,expected,observed,verdict","verdict_header");
        using(var fs=new FileStream(manifestPath,FileMode.CreateNew,FileAccess.Write,FileShare.None)){
          byte[] bytes=new UTF8Encoding(false,true).GetBytes(manifest);fs.Write(bytes,0,bytes.Length);fs.Flush(true);
        }
      }catch{
        CloseWriter(ref events,"events");CloseWriter(ref verdicts,"verdicts");throw;
      }
    }
    static StreamWriter OpenWriter(string path){
      var fs=new FileStream(path,FileMode.CreateNew,FileAccess.Write,FileShare.Read);
      try{var w=new StreamWriter(fs,new UTF8Encoding(false,true));w.NewLine="\n";return w;}
      catch{fs.Dispose();throw;}
    }
    static string J(string s){return "\""+(s??"").Replace("\\","\\\\").Replace("\"","\\\"").Replace("\r","\\r").Replace("\n","\\n").Replace("\t","\\t")+"\"";}
    static string C(string s){return "\""+(s??"").Replace("\"","\"\"")+"\"";}
    void Hit(string stage){if(inject!=null)inject(stage);}
    void Fail(string stage){Fault=true;if(FaultStage==null)FaultStage=stage;}
    void Record(StreamWriter w,List<string> expected,string line,string stage){
      Hit(stage);w.WriteLine(line);expected.Add(line);
    }
    void Write(string body){
      if(sealedEvidence||Fault||sequence>=12000){Fail("event_admission");Dropped++;return;}
      try{Record(events,expectedEvents,"{\"run_id\":"+J(runId)+",\"seq\":"+(++sequence)+",\"utc\":"+J(DateTime.UtcNow.ToString("o"))+",\"ticks\":"+Stopwatch.GetTimestamp()+","+body+"}","event_write");}
      catch{Fail("event_write");Dropped++;}
    }
    public void Event(string id,string kind,string status,long generation,string before,string after,string movement){
      Write("\"op_id\":"+J(id)+",\"generation\":"+generation+",\"event\":"+J(kind)+",\"status\":"+J(status)+",\"before\":"+J(before)+",\"after\":"+J(after)+",\"cursor\":"+J(movement));
    }
    public void Own(string source,string instance,long generation,string kind){
      long n;sourceSeq.TryGetValue(source,out n);sourceSeq[source]=++n;
      Write("\"event\":"+J(kind)+",\"source\":"+J(source)+",\"instance\":"+J(instance)+",\"source_seq\":"+n+",\"generation\":"+generation);
    }
    public void Verdict(string name,string expected,string observed,string status){
      if(sealedEvidence)return;
      try{Record(verdicts,expectedVerdicts,C(name)+","+C(expected)+","+C(observed)+","+C(status),"verdict_write");}
      catch{Fail("verdict_write");}
    }
    void CloseWriter(ref StreamWriter w,string journal){
      if(w==null)return;
      try{Hit(journal+"_flush");w.Flush();((FileStream)w.BaseStream).Flush(true);}catch{Fail(journal+"_flush");}
      // Close even after flush error and even for injected close faults. Real close failures
      // are treated identically: no final publication.
      try{Hit(journal+"_close");}catch{Fail(journal+"_close");}
      try{w.Dispose();}catch{Fail(journal+"_close");}
      finally{w=null;}
    }
    static void ValidateClosed(string path,string exact){
      using(var fs=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.None))
      using(var rd=new StreamReader(fs,new UTF8Encoding(false,true),false)){
        if(rd.ReadToEnd()!=exact)throw new IOException("journal mismatch");
      }
    }
    static string Expected(List<string> lines){return lines.Count==0?"":String.Join("\n",lines.ToArray())+"\n";}
    public bool FinalizeEvidence(){
      if(sealedEvidence)return Published;
      sealedEvidence=true;
      CloseWriter(ref events,"events");CloseWriter(ref verdicts,"verdicts");
      if(Fault)return false;
      try{
        Hit("validate");
        ValidateClosed(manifestPath,manifest);
        ValidateClosed(eventsPath,Expected(expectedEvents));
        ValidateClosed(provisionalPath,Expected(expectedVerdicts));
        if(sequence!=expectedEvents.Count||Dropped!=0||expectedVerdicts.Count<2||File.Exists(finalPath))throw new IOException("incomplete journal");
      }catch{Fail("validate");return false;}
      try{
        // The only authority to publish is this same-directory, non-overwriting
        // atomic rename, AFTER all verified streams are closed.
        Hit("rename");File.Move(provisionalPath,finalPath);Published=true;return true;
      }catch{Fail("rename");return false;}
    }
    public static string DisplayStatus(string status,bool published){
      return published||status=="FAIL"||status=="NOT_RUN"?status:"INCONCLUSO";
    }
    public void Dispose(){
      if(sealedEvidence)return;
      sealedEvidence=true;Fail("aborted_before_publication");
      CloseWriter(ref events,"events");CloseWriter(ref verdicts,"verdicts");
    }
  }

  static class SelfTest {
    static int checks,fail;
    static Evidence e;
    static void Check(string name,bool ok,string expected,string observed){
      checks++;if(!ok)fail++;e.Verdict(name,expected,observed,ok?"PASS":"FAIL");Console.WriteLine((ok?"PROVISIONAL PASS ":"FAIL ")+name);
    }
    static void Check(string name,bool ok,string expected){Check(name,ok,expected,ok?"matched":"mismatch");}
    static Request Req(Target b,Grant g,Act k,string id,string text="",long? rev=null){
      return new Request{Target=b.Nonce,Token=g.Token,Generation=g.Generation,Id=id,Kind=k,Text=text,ExpectedRevision=rev??b.Revision};
    }
    static Probe Stable(){return new Probe{Known=true,Focus=1,Cursor=new Point(5,7)};}
    static bool TransactionCase(string stage){
      bool fired=false;
      using(var tx=new Evidence("fault-"+stage,delegate(string s){if(!fired&&s==stage){fired=true;throw new IOException("synthetic fault");}})){
        tx.Event("synthetic-id","synthetic","confirmed",1,"A","A","not_measured");
        tx.Verdict("candidate","valid evidence","synthetic","PASS");
        tx.Verdict("observed_failure","preserve violation","synthetic","FAIL");
        bool ok=tx.FinalizeEvidence();
        string temp=Path.Combine(tx.PathName,"verdicts.provisional.csv");
        return fired&&!ok&&!tx.Published&&tx.Fault&&tx.FaultStage==stage&&
          !File.Exists(Path.Combine(tx.PathName,"verdicts.csv"))&&File.Exists(temp)&&
          File.ReadAllText(temp).Contains("\"observed_failure\",\"preserve violation\",\"synthetic\",\"FAIL\"");
      }
    }
    static void EvidenceTests(){
      foreach(string stage in new[]{"event_write","verdict_write","events_flush","verdicts_flush","events_close","verdicts_close","rename"})
        Check("transaction_fail_"+stage,TransactionCase(stage),"fault and no final verdict; preserve observed fail");
      using(var tx=new Evidence("synthetic-publication")){
        tx.Event("synthetic","test","confirmed",1,"A","A","not_measured");
        tx.Verdict("candidate","known","synthetic","PASS");tx.Verdict("violation","known","synthetic","FAIL");
        bool ok=tx.FinalizeEvidence();string final=Path.Combine(tx.PathName,"verdicts.csv");
        Check("transaction_publish_closed",ok&&tx.Published&&!tx.Fault&&File.Exists(final)&&
          !File.Exists(Path.Combine(tx.PathName,"verdicts.provisional.csv"))&&
          File.ReadAllText(final).Contains("\"violation\",\"known\",\"synthetic\",\"FAIL\"")&&
          tx.FinalizeEvidence(),"published only once; full verdict retains FAIL");
      }
      var interrupted=new Evidence("synthetic-interruption");
      interrupted.Verdict("candidate","known","synthetic","PASS");interrupted.Dispose();
      Check("transaction_aborted_before_publication",!interrupted.FinalizeEvidence()&&!interrupted.Published&&
        interrupted.FaultStage=="aborted_before_publication"&&File.Exists(Path.Combine(interrupted.PathName,"verdicts.provisional.csv"))&&
        !File.Exists(Path.Combine(interrupted.PathName,"verdicts.csv")),"close without publication, provisional only");
      Evidence corrupt=null;
      using(corrupt=new Evidence("synthetic-corruption",delegate(string stage){
        if(stage=="validate")File.AppendAllText(Path.Combine(corrupt.PathName,"events.jsonl"),"synthetic corruption\n");
      })){
        corrupt.Event("synthetic","test","confirmed",1,"A","A","not_measured");
        corrupt.Verdict("candidate","known","synthetic","PASS");
        Check("transaction_readback_mismatch",!corrupt.FinalizeEvidence()&&corrupt.FaultStage=="validate"&&
          !File.Exists(Path.Combine(corrupt.PathName,"verdicts.csv")),"readback mismatch cannot publish");
      }
      Check("transaction_display_preserves_fail",Evidence.DisplayStatus("FAIL",false)=="FAIL"&&
        Evidence.DisplayStatus("PASS",false)=="INCONCLUSO"&&Evidence.DisplayStatus("PASS_MUESTREO",false)=="INCONCLUSO"&&
        Evidence.DisplayStatus("NOT_RUN",false)=="NOT_RUN"&&Evidence.DisplayStatus("PASS",true)=="PASS",
        "failed evidence cannot display positive verdict; observed FAIL preserved");
    }
    static void CalibrationTests(){
      var stable=Stable();var moved=new Probe{Known=true,Focus=2,Cursor=new Point(8,9)};
      Coverage exact=new Coverage(1000000);exact.Begin(0);exact.Add(0,0,stable);exact.Add(10000,10000,moved);exact.Finish(10000);
      SamplerSnapshot at=exact.Snapshot(true,true,0);
      Check("calibration_exact_10ms",at.MaxGapMs==10.0&&VerdictLogic.CalibrationAdmission(true,at,true),"exactly 10ms accepted with controls");
      Coverage gap=new Coverage(1000000);gap.Begin(0);gap.Add(0,0,stable);gap.Add(10001,10001,moved);gap.Finish(10001);
      Check("calibration_10_001ms_denied",gap.MaxGapMs>10.0&&!VerdictLogic.CalibrationAdmission(true,gap.Snapshot(true,true,0),true),"10.001ms rejected");
      Coverage missing=new Coverage(1000000);missing.Begin(0);missing.Add(0,0,stable);missing.Add(1000,1000,moved);missing.Add(2000,2000,new Probe{Known=false,Focus=1});missing.Finish(2000);
      SamplerSnapshot ms=missing.Snapshot(true,true,0);
      Check("calibration_unknown_denied",ms.Missing==1&&ms.FocusTransitions>0&&ms.CursorTransitions>0&&!VerdictLogic.CalibrationAdmission(true,ms,true),"unknown sample denied even with both controls");
      Check("calibration_incomplete_fixture_denied",!VerdictLogic.CalibrationAdmission(false,at,true)&&
        !VerdictLogic.CalibrationAdmission(true,at,false)&&!VerdictLogic.CalibrationAdmission(true,null,true),"completion and live identities required");
      Check("calibration_positive_controls",!VerdictLogic.CalibrationAdmission(true,new SamplerSnapshot(true,true,true,2,0,0,0,1,5,0),true)&&
        !VerdictLogic.CalibrationAdmission(true,new SamplerSnapshot(true,true,true,2,0,0,1,0,5,0),true),"both positive controls required");
      Check("calibration_bad_health_denied",!VerdictLogic.CalibrationAdmission(true,exact.Snapshot(false,true,0),true)&&
        !VerdictLogic.CalibrationAdmission(true,exact.Snapshot(true,false,0),true)&&
        !VerdictLogic.CalibrationAdmission(true,new SamplerSnapshot(true,true,false,2,0,0,1,1,5,0),true)&&
        !VerdictLogic.CalibrationAdmission(true,new SamplerSnapshot(true,true,true,1,0,0,1,1,5,0),true)&&
        !VerdictLogic.CalibrationAdmission(true,new SamplerSnapshot(true,true,true,2,1,0,1,1,5,0),true)&&
        !VerdictLogic.CalibrationAdmission(true,new SamplerSnapshot(true,true,true,2,0,1,1,1,5,0),true)&&
        !VerdictLogic.CalibrationAdmission(true,new SamplerSnapshot(true,true,true,2,0,0,1,1,5,5),true)&&
        !VerdictLogic.CalibrationAdmission(true,new SamplerSnapshot(true,true,true,2,0,0,1,1,Double.NaN,0),true),
        "unreliable, missing, timer, join, error and invalid interval denied");
    }
    public static int Run(){
      long clock=0;
      Target b=new Target(true,()=>clock,1000), c=new Target(false), a=new Target(false);
      using(e=new Evidence("selftest")){
        Check("manual_authorization_only_B",a.Authorize(TimeSpan.FromMinutes(5))==null&&c.Authorize(TimeSpan.FromMinutes(5))==null,"A/C cannot grant");
        Check("invalid_ttl",b.Authorize(TimeSpan.FromMinutes(6))==null,"denied");
        Grant g=b.Authorize(TimeSpan.FromMinutes(5));
        Check("valid_grant",g!=null&&b.Authorized(),"authorized");
        foreach(Act k in new[]{Act.Toggle,Act.Increment,Act.Draft}){
          int start=b.Effects;bool yes=true;
          for(int i=0;i<100;i++){
            Request r=Req(b,g,k,k+"-"+i,k==Act.Draft?"synthetic-"+i:"");
            Result res=b.Apply(r);e.Event(r.Id,k.ToString(),res.Status,g.Generation,"pure_model","pure_model","not_measured");yes&=res.Effect&&res.Status=="confirmed";
          }
          Check("100_"+k,yes&&b.Effects-start==100,"100 effects",(b.Effects-start)+" effects");
        }
        Check("toggle_parity",!b.Signal,"false",b.Signal.ToString());
        Check("counter_exact",b.Count==100,"100",b.Count.ToString());
        Check("draft_exact",b.Draft=="synthetic-99"&&b.Revision==300,"synthetic-99 rev300","revision "+b.Revision);
        Request q=Req(b,g,Act.Increment,"unique");
        Result first=b.Apply(q),second=b.Apply(q);
        Check("duplicate_has_no_effect",first.Effect&&!second.Effect&&second.Status=="duplicate_confirmed"&&b.Count==101,"one effect",second.Status);
        Request altered=Req(b,g,Act.Toggle,"unique","",q.ExpectedRevision);
        Check("same_id_different_payload",b.Apply(altered).Status=="denied_id_conflict","denied");
        Request wrong=Req(b,g,Act.Increment,"wrong");wrong.Target=c.Nonce;
        Check("target_mismatch",b.Apply(wrong).Status=="denied_target"&&c.Apply(wrong).Status=="denied_target","denied both");
        Check("decoy_and_human_untouched",a.Effects==0&&c.Effects==0&&a.Count==0&&c.Count==0,"zero effects");
        Request bad=Req(b,g,Act.Toggle,"wrong-token");bad.Token="other";
        Check("bad_token",b.Apply(bad).Status=="denied_identity","denied");
        Request rev=Req(b,g,Act.Draft,"bad-rev","invalid",b.Revision-1);
        Check("outdated_revision",b.Apply(rev).Status=="denied_draft_conflict","denied");
        b.ManualDraft("human-synthetic");Request draft=Req(b,g,Act.Draft,"human","agent");
        Check("human_draft_protected",b.Apply(draft).Status=="denied_draft_conflict"&&b.Draft=="human-synthetic","human preserved");
        Check("human_preflight_zero_effects",!VerdictLogic.Preflight(b.HumanDraft,true,true,true,2000)&&b.Effects==301,"denied before effect",b.Effects.ToString());
        b.ManualDraft("");
        Check("oversize_draft",b.Apply(Req(b,g,Act.Draft,"too-long",new string('x',161))).Status=="denied_length","denied");
        Check("missing_id",b.Apply(Req(b,g,Act.Toggle,"")).Status=="denied_id","denied");
        Check("invalid_kind",b.Apply(Req(b,g,(Act)99,"invalid")).Status=="denied_kind","denied");
        long before=b.Revision; b.ManualToggle();b.ManualIncrement();b.ManualDraft("");
        Check("manual_revision_global",b.Revision==before+3,"revision +3",b.Revision.ToString());
        foreach(Act k in new[]{Act.Toggle,Act.Increment,Act.Draft}){
          Result stale=b.Apply(Req(b,g,k,"stale-"+k,k==Act.Draft?"draft":"",b.Revision-1));
          Check("stale_"+k,!stale.Effect&&(stale.Status=="denied_revision"||stale.Status=="denied_draft_conflict"),"stale denied",stale.Status);
        }
        b.Revoke();
        Check("revoked",b.Apply(Req(b,g,Act.Toggle,"after-revoke")).Status=="denied_inactive"&&!b.HasLast,"denied and indicator cleared");
        Grant newer=b.Authorize(TimeSpan.FromSeconds(1));
        Check("new_generation",newer.Generation!=g.Generation&&b.Apply(Req(b,g,Act.Increment,"old")).Status=="denied_identity","stale denied");
        int pre=b.Effects;
        Request retry=Req(b,newer,Act.Increment,"unique","",q.ExpectedRevision);
        Result reused=b.Apply(retry);
        Check("deduplicate_across_reauthorize",!reused.Effect&&reused.Status=="duplicate_confirmed"&&b.Effects==pre,"no second effect",reused.Status);
        retry.Kind=Act.Toggle;
        Check("conflict_across_reauthorize",b.Apply(retry).Status=="denied_id_conflict","conflict denied");
        // Wall UTC is not part of the authorization API. Only the injected ticks decide TTL.
        clock=999;Check("monotonic_before_expiry",b.Authorized(),"still authorized");
        clock=1000;Check("exact_expiry",b.Apply(Req(b,newer,Act.Toggle,"expiry")).Status=="denied_inactive","denied");
        Target replacement=new Target(true);Grant rg=replacement.Authorize(TimeSpan.FromMinutes(5));
        Check("replacement_nonce",replacement.Apply(Req(b,g,Act.Increment,"recreate")).Status=="denied_target"&&rg.Target!=g.Target,"new identity");
        Target capTarget=new Target(true,()=>clock,1000);Grant cap=capTarget.Authorize(TimeSpan.FromMinutes(5));bool capped=true;Request cap0=null;
        for(int i=0;i<2000;i++){Request r=Req(capTarget,cap,Act.Toggle,"cap"+i);if(i==0)cap0=r;capped&=capTarget.Apply(r).Effect;}
        Check("bounded_dedup",capped&&capTarget.Apply(Req(capTarget,cap,Act.Toggle,"overflow")).Status=="denied_capacity","new denied at 2000");
        Check("dedup_preserved_when_full",capTarget.Apply(cap0).Status=="duplicate_confirmed","duplicate not reapplied");
        capTarget.Revoke();Grant capNew=capTarget.Authorize(TimeSpan.FromMinutes(5));
        Check("capacity_preserved_across_grant",!capTarget.Apply(Req(capTarget,capNew,Act.Toggle,"new-overflow")).Effect&&capTarget.SeenCount==2000,"fail closed");
        Check("focus_guard_and_health",!VerdictLogic.Preflight(false,true,false,true,2000)&&!VerdictLogic.Preflight(false,true,true,false,2000)&&VerdictLogic.Preflight(false,true,true,true,300),"reject improper admission");
        Check("violation_first_partial",VerdictLogic.Effects(false,true,false)=="FAIL"&&VerdictLogic.Effects(false,false,false)=="INCONCLUSO","violations cannot be masked by interruption");
        Check("probe_not_run",VerdictLogic.Probe(false,false)=="NOT_RUN"&&VerdictLogic.Probe(true,false)=="FAIL","not run separated");
        Check("focus_trial_violation_first",VerdictLogic.FocusCondition(true,true)=="FAIL","focus contract violation");
        Coverage cover=new Coverage(1000);Probe stable=Stable();
        cover.Begin(0);cover.Add(0,0,stable);cover.Add(2,2,stable);cover.Add(12,12,stable);cover.Finish(22);
        Check("coverage_exact_10ms_allowed",cover.Reliable(true,true)&&cover.MaxGapMs==10,"10ms accepted",cover.MaxGapMs.ToString());
        Coverage gap=new Coverage(1000);gap.Begin(0);gap.Add(0,0,stable);gap.Add(11,11,stable);gap.Finish(11);
        Check("coverage_gap_over_10ms",!gap.Reliable(true,true)&&VerdictLogic.Coverage(gap.Snapshot(true,true,0))=="FAIL","coverage fails",gap.MaxGapMs.ToString());
        Coverage tail=new Coverage(1000);tail.Begin(0);tail.Add(0,0,stable);tail.Add(2,2,stable);tail.Finish(13);
        Check("coverage_stop_tail_gap",!tail.Reliable(true,true),"coverage fails tail",tail.MaxGapMs.ToString());
        Coverage missing=new Coverage(1000);missing.Begin(0);missing.Add(0,0,stable);missing.Add(2,2,new Probe{Known=false});missing.Finish(2);
        Check("coverage_missing_sample",!missing.Reliable(true,true)&&missing.Missing==1,"inconclusive missing","missing="+missing.Missing);
        Coverage error=new Coverage(1000);error.Begin(0);error.Add(0,0,stable);error.Add(2,2,stable);error.Errors++;error.Finish(2);
        Check("coverage_timer_error",!error.Reliable(true,true),"inconclusive error","errors="+error.Errors);
        Check("coverage_unsupported_timer",!cover.Reliable(false,true),"inconclusive unsupported");
        Check("coverage_unjoined_stop",!cover.Reliable(true,false),"inconclusive stop");
        Coverage backwards=new Coverage(1000);backwards.Begin(0);backwards.Add(10,10,stable);backwards.Add(2,2,stable);backwards.Finish(12);
        Check("coverage_clock_backwards",!backwards.Reliable(true,true)&&backwards.Errors>0,"inconclusive invalid time");
        Coverage bracket=new Coverage(1000);bracket.Begin(0);bracket.Add(0,3,stable);bracket.Add(9,11,stable);bracket.Finish(11);
        Check("coverage_conservative_bracket",bracket.MaxGapMs==11&&VerdictLogic.Coverage(bracket.Snapshot(true,true,0))=="FAIL","gap = next end - previous begin",bracket.MaxGapMs.ToString());
        Coverage startup=new Coverage(1000);startup.Begin(0);startup.Add(12,13,stable);startup.Add(14,14,stable);startup.Finish(14);
        Check("coverage_start_gap",startup.MaxGapMs==13,"includes ready/start boundary",startup.MaxGapMs.ToString());
        Coverage tailBack=new Coverage(1000);tailBack.Begin(0);tailBack.Add(0,3,stable);tailBack.Add(4,5,stable);tailBack.Finish(4);
        Check("coverage_tail_backwards",tailBack.Errors>0&&!tailBack.Reliable(true,true),"invalid end not ignored");
        Check("physical_move_unknown_not_attributed",VerdictLogic.Interference(true,true,true)=="INCONCLUSO","not attribution");
        // This real timer test uses a synthetic provider only: never reads mouse/window.
        PassiveSampler ps=new PassiveSampler(delegate{return stable;});
        bool launched=ps.Start();
        if(launched)System.Threading.Thread.Sleep(250);
        SamplerSnapshot ss=ps.Stop();int stoppedSamples=ss.Samples;
        System.Threading.Thread.Sleep(20);SamplerSnapshot ss2=ps.Stop();
        Check("native_timer_bounded_stop",ss.Joined&&ss2.Samples==stoppedSamples,"joined and immutable snapshot","joined="+ss.Joined+" count="+ss.Samples);
        Check("native_timer_fail_closed",launched?ss.TimerReady:!ss.Reliable,"unsupported cannot pass","started="+launched+" ready="+ss.TimerReady);
        string ns="supported="+ss.TimerReady+" samples="+ss.Samples+" max_gap_ms="+ss.MaxGapMs.ToString("F3",CultureInfo.InvariantCulture)+" errors="+ss.Errors+" native_error="+ss.NativeError;
        Console.WriteLine("PROVISIONAL NATIVE_TIMER synthetic provider: "+ns+" verdict="+VerdictLogic.Coverage(ss));
        e.Verdict("native_timer_synthetic_provider","2ms target; <=10ms observed gap; no missing",ns,VerdictLogic.Coverage(ss));
        // Pure health classifier: no dependence on scheduler.
        Check("first_sample_health",!PassiveSampler.Admissible(new ProbeHealth(100,true,false,1),900,1000)&&!PassiveSampler.Admissible(new ProbeHealth(100,true,true,2),101,1000)&&PassiveSampler.Admissible(new ProbeHealth(100,true,true,1),105,1000),"only recent, known A allowed");
        Check("first_sample_clock_backwards",!PassiveSampler.Admissible(new ProbeHealth(100,true,true,1),99,1000),"backwards rejected");
        // Simulated blocked provider: do not read live metrics, restart or dispose events while worker owns them.
        var entered=new System.Threading.ManualResetEvent(false);var release=new System.Threading.ManualResetEvent(false);
        PassiveSampler blocked=new PassiveSampler(delegate{entered.Set();release.WaitOne();return stable;});
        bool busyStarted=blocked.Start();SamplerSnapshot blockedStop=blocked.Stop();
        if(entered.WaitOne(0)){
          Check("late_stop_no_live_snapshot",!blockedStop.Joined&&blockedStop.Samples==0&&!blockedStop.Reliable&&!blocked.Start(),"invalidation and no restart");
        }else{
          Console.WriteLine("NOT_RUN late_stop worker unsupported");e.Verdict("late_stop_no_live_snapshot","supported native timer and blocked provider","supported timer unavailable","NOT_RUN");
        }
        release.Set();SamplerSnapshot afterRelease=blocked.Stop();
        if(!afterRelease.Joined){System.Threading.Thread.Sleep(50);afterRelease=blocked.Stop();}
        Check("late_stop_eventual_join",afterRelease.Joined,"worker completed before disposing events");
        entered.Dispose();release.Dispose();
        CalibrationTests();EvidenceTests();
        e.Verdict("gui_event_calibration","independent A/B/C journals and calibration before/after","synthetic only","NOT_RUN");
        e.Verdict("gui_physical_interference","actual fixture samples + calibrated attribution","no GUI initialized","NOT_RUN");
        bool evidenceOk=e.FinalizeEvidence();
        if(!evidenceOk){
          Console.WriteLine("SUMMARY INCONCLUSO: evidence not published; observed functional FAIL="+fail+"; stage="+e.FaultStage+"; "+e.PathName);
          return 1;
        }
        Console.WriteLine("SUMMARY "+(checks-fail)+"/"+checks+" PASS; 300 synthetic normal effects + bounded-state stress; GUI NOT initialized; finalized evidence; "+e.PathName);
      }
      return fail>0?1:0;
    }
  }
  sealed class Pad : Panel {
    readonly Target target;
    public Pad(Target t){target=t;DoubleBuffered=true;Size=new Size(440,180);BackColor=Color.FromArgb(22,49,47);ForeColor=Color.White;TabStop=false;}
    protected override void OnPaint(PaintEventArgs e){
      base.OnPaint(e);
      Graphics g=e.Graphics;
      using(Font label=new Font("Segoe UI",12,FontStyle.Bold))
      using(Brush white=new SolidBrush(Color.White))
      using(Brush green=new SolidBrush(Color.LawnGreen))
      using(Brush dim=new SolidBrush(Color.FromArgb(19,96,74)))
      using(Pen outline=new Pen(Color.Black,2)){
        string[] text={target.Signal?"SEÑAL ON":"SEÑAL OFF","CONTADOR "+target.Count,"BORRADOR"};
        for(int i=0;i<3;i++){
          Rectangle rect=new Rectangle(10+i*142,30,132,70);
          g.FillRectangle(dim,rect);g.DrawString(text[i],label,white,rect.X+5,rect.Y+22);
        }
        g.DrawString("Cursor verde: última operación semántica",label,white,10,120);
        if(target.HasLast){
          int x=64+142*(int)target.Last,y=64;
          Point[] p={new Point(x,y),new Point(x+2,y+25),new Point(x+9,y+18),new Point(x+15,y+30),new Point(x+22,y+26),new Point(x+15,y+14),new Point(x+25,y+14)};
          g.FillPolygon(green,p);g.DrawPolygon(outline,p);
        }
      }
    }
    protected override void OnMouseDown(MouseEventArgs e){
      base.OnMouseDown(e);
      if(e.Y>=30 && e.Y<100){
        int i=(e.X-10)/142;
        if(i==0) target.ManualToggle();
        else if(i==1)target.ManualIncrement();
        Invalidate();
      }
    }
  }
  sealed class Fixture : Form {
    public Target Model {get;private set;}
    public TextBox DraftBox {get;private set;}
    public Pad Surface {get;private set;}
    bool internalUpdate;
    public Fixture(string label,bool cooperative){
      Model=new Target(cooperative);
      Text=label;Size=new Size(485,350);StartPosition=FormStartPosition.Manual;
      Surface=new Pad(Model){Location=new Point(12,15)};
      DraftBox=new TextBox{Multiline=true,Location=new Point(12,200),Size=new Size(440,65),MaxLength=160};
      DraftBox.TextChanged+=(s,e)=>{if(!internalUpdate)Model.ManualDraft(DraftBox.Text);};
      Controls.Add(Surface);Controls.Add(DraftBox);
      Label notice=new Label{Text=cooperative?"B: destino cooperativo; no mueves el mouse físico.":"C: señuelo independiente; sin autorización.",Location=new Point(12,274),AutoSize=true};
      Controls.Add(notice);
    }
    public Result Receive(Request r){
      Result x=Model.Apply(r);
      if(x.Effect){
        if(r.Kind==Act.Draft){
          internalUpdate=true;
          try{DraftBox.Text=Model.Draft;}finally{internalUpdate=false;}
        }
        Surface.Invalidate();
      }
      return x;
    }
    public void RefreshState(){Surface.Invalidate();}
  }
  struct Sample {
    public string Focus;
    public bool CursorKnown;
    public Point Cursor;
  }
  static class Observer {
    [DllImport("user32.dll")] internal static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] internal static extern bool GetPhysicalCursorPos(out Point p);
    public static Sample Capture(Form a,Form b,Form c){
      IntPtr h=GetForegroundWindow(); Form selected=null;string name="outside";
      if(a.IsHandleCreated&&h==a.Handle){selected=a;name="A";}
      else if(b.IsHandleCreated&&h==b.Handle){selected=b;name="B";}
      else if(c.IsHandleCreated&&h==c.Handle){selected=c;name="C";}
      Sample s=new Sample{Focus=name};
      if(selected!=null){
        Control x=selected.ActiveControl;s.Focus=name+"/"+(x==null?"none":x.Name);
        Point p;try{s.CursorKnown=GetPhysicalCursorPos(out p);if(s.CursorKnown)s.Cursor=p;}catch(EntryPointNotFoundException){s.CursorKnown=false;}
      }
      return s;
    }
    public static string Move(Sample a,Sample b){
      if(!a.CursorKnown||!b.CursorKnown)return "not_measured";
      return a.Cursor==b.Cursor?"same_sample":"changed_sample";
    }
  }
  sealed class Probe {
    public int Focus;
    public bool Known;
    public Point Cursor;
  }

  sealed class SamplerSnapshot {
    public readonly bool Joined,TimerReady,Reliable;
    public readonly int Samples,Missing,Errors,FocusTransitions,CursorTransitions,NativeError;
    public readonly double MaxGapMs;
    public SamplerSnapshot(bool joined,bool ready,bool reliable,int samples,int missing,int errors,int focuses,int cursors,double gap,int nativeError){
      Joined=joined;TimerReady=ready;Reliable=reliable;Samples=samples;Missing=missing;Errors=errors;FocusTransitions=focuses;CursorTransitions=cursors;MaxGapMs=gap;NativeError=nativeError;
    }
    public static SamplerSnapshot Unjoined(){return new SamplerSnapshot(false,false,false,0,0,0,0,0,0,0);}
  }
  sealed class Coverage {
    readonly long frequency;
    long begin,lastBegin,lastEnd;
    bool started,finished;
    int oldFocus;Point oldPoint;bool oldKnown;
    public int Samples,FocusTransitions,CursorTransitions,Missing,Errors;
    public double MaxGapMs;
    public Coverage(long f){if(f<=0)throw new ArgumentException("frequency");frequency=f;}
    public void Begin(long t){if(started){Errors++;return;}started=true;begin=t;}
    void Gap(long start,long end){
      if(end<start){Errors++;return;}
      MaxGapMs=Math.Max(MaxGapMs,(end-start)*1000.0/frequency);
    }
    public void Add(long from,long to,Probe p){
      if(!started||finished||to<from||from<begin||(Samples>0&&from<lastEnd)){Errors++;return;}
      Gap(Samples==0?begin:lastBegin,to);
      if(p==null){p=new Probe();Errors++;}
      if(!p.Known)Missing++;
      if(Samples>0){
        if(p.Focus!=oldFocus)FocusTransitions++;
        if(p.Known&&oldKnown&&p.Cursor!=oldPoint)CursorTransitions++;
      }
      oldFocus=p.Focus;oldPoint=p.Cursor;oldKnown=p.Known;lastBegin=from;lastEnd=to;Samples++;
    }
    public void Finish(long t){
      if(!started||finished){Errors++;return;}finished=true;
      if(Samples==0){Errors++;return;}
      if(t<lastEnd){Errors++;return;}
      Gap(lastBegin,t);
    }
    public bool Reliable(bool timerReady,bool joined){return timerReady&&joined&&started&&finished&&Samples>=2&&Missing==0&&Errors==0&&MaxGapMs<=10.0;}
    public SamplerSnapshot Snapshot(bool timerReady,bool joined,int nativeError){
      if(!joined)return SamplerSnapshot.Unjoined();
      return new SamplerSnapshot(true,timerReady,Reliable(timerReady,true),Samples,Missing,Errors,FocusTransitions,CursorTransitions,MaxGapMs,nativeError);
    }
  }
  sealed class ProbeHealth {
    public readonly long End; public readonly bool TimerReady,Known;public readonly int Focus;
    public ProbeHealth(long end,bool timerReady,bool known,int focus){End=end;TimerReady=timerReady;Known=known;Focus=focus;}
  }
  sealed class PassiveSampler {
    const int PeriodMs=2;
    const int MaxDurationMs=30000;
    readonly Func<Probe> provider;
    readonly System.Threading.Thread thread;
    readonly System.Threading.ManualResetEvent stopSignal=new System.Threading.ManualResetEvent(false);
    readonly System.Threading.ManualResetEvent readySignal=new System.Threading.ManualResetEvent(false);
    readonly Coverage coverage=new Coverage(Stopwatch.Frequency);
    volatile ProbeHealth health;
    volatile bool workerEnded;
    bool timerReady,started,stopRequested,disposed;
    int nativeError;
    SamplerSnapshot frozen;
    [DllImport("kernel32.dll",CharSet=CharSet.Unicode,SetLastError=true)]
    static extern IntPtr CreateWaitableTimerExW(IntPtr attrs,string name,uint flags,uint access);
    [DllImport("kernel32.dll",SetLastError=true)]
    [return:MarshalAs(UnmanagedType.Bool)]static extern bool SetWaitableTimer(IntPtr timer,ref long due,int period,IntPtr callback,IntPtr arg,bool resume);
    [DllImport("kernel32.dll",SetLastError=true)]
    [return:MarshalAs(UnmanagedType.Bool)]static extern bool CancelWaitableTimer(IntPtr timer);
    [DllImport("kernel32.dll",SetLastError=true)]
    [return:MarshalAs(UnmanagedType.Bool)]static extern bool CloseHandle(IntPtr handle);
    [DllImport("kernel32.dll",SetLastError=true)]
    static extern uint WaitForMultipleObjects(uint count,[In] IntPtr[] handles,bool waitAll,uint milliseconds);
    public PassiveSampler(IntPtr a,IntPtr b,IntPtr c):this(delegate{
      IntPtr h=Observer.GetForegroundWindow();int focus=h==a?1:h==b?2:h==c?3:0;
      Point cursor=new Point();bool known=focus!=0&&Observer.GetPhysicalCursorPos(out cursor);
      return new Probe{Focus=focus,Known=known,Cursor=cursor};
    }){}
    public PassiveSampler(Func<Probe> p){provider=p;thread=new System.Threading.Thread(Run){IsBackground=true,Name="L0_2 passive sampler"};}
    public static bool Admissible(ProbeHealth h,long now,long frequency){
      return h!=null&&h.TimerReady&&h.Known&&h.Focus==1&&now>=h.End&&(now-h.End)*1000.0/frequency<=10.0;
    }
    public bool HealthyA(){return started&&!stopRequested&&!workerEnded&&Admissible(health,Stopwatch.GetTimestamp(),Stopwatch.Frequency);}
    public bool Start(){
      if(started||stopRequested||disposed)return false;
      started=true;thread.Start();
      bool signaled=readySignal.WaitOne(1000);
      return signaled&&HealthyA();
    }
    public SamplerSnapshot Stop(){
      if(frozen!=null)return frozen;
      if(!started){CloseSignals();return SamplerSnapshot.Unjoined();}
      if(!stopRequested){stopRequested=true;stopSignal.Set();}
      if(!thread.Join(1000))return SamplerSnapshot.Unjoined();
      // Only the joined worker publishes coverage; UI never reads mutable counters.
      frozen=coverage.Snapshot(timerReady,true,nativeError);CloseSignals();return frozen;
    }
    public bool TryCollect(out SamplerSnapshot snapshot){
      if(frozen!=null){snapshot=frozen;return true;}
      if(!started||!stopRequested||!thread.Join(0)){snapshot=SamplerSnapshot.Unjoined();return false;}
      frozen=coverage.Snapshot(timerReady,true,nativeError);CloseSignals();snapshot=frozen;return true;
    }
    void CloseSignals(){if(disposed)return;disposed=true;stopSignal.Dispose();readySignal.Dispose();}
    void NativeFailure(){nativeError=Marshal.GetLastWin32Error();coverage.Errors++;}
    void TakeSample(){
      long from=Stopwatch.GetTimestamp();Probe p=provider();long to=Stopwatch.GetTimestamp();
      coverage.Add(from,to,p);health=new ProbeHealth(to,timerReady,p!=null&&p.Known,p==null?0:p.Focus);
    }
    void Run(){
      IntPtr wt=IntPtr.Zero;bool armed=false;
      coverage.Begin(Stopwatch.GetTimestamp());
      try{
        wt=CreateWaitableTimerExW(IntPtr.Zero,null,0x2,0x100002);
        if(wt==IntPtr.Zero){NativeFailure();return;}
        long due=-PeriodMs*10000L;
        if(!SetWaitableTimer(wt,ref due,PeriodMs,IntPtr.Zero,IntPtr.Zero,false)){NativeFailure();return;}
        armed=true;timerReady=true;long begin=Stopwatch.GetTimestamp();
        TakeSample();readySignal.Set();
        // Handles retained by UI until Join succeeds; stop index takes precedence.
        IntPtr[] waits={stopSignal.SafeWaitHandle.DangerousGetHandle(),wt};
        while(true){
          uint result=WaitForMultipleObjects(2,waits,false,500);
          if(result==0)break;
          if(result!=1){if(result==0xFFFFFFFF)NativeFailure();else coverage.Errors++;break;}
          TakeSample();
          if((Stopwatch.GetTimestamp()-begin)*1000.0/Stopwatch.Frequency>MaxDurationMs){coverage.Errors++;break;}
        }
      }catch(EntryPointNotFoundException){coverage.Errors++;}
      catch(System.ComponentModel.Win32Exception){NativeFailure();}
      catch(Exception){coverage.Errors++;}
      finally{
        // Finish on the producer thread AFTER the final sample to avoid the late-sample race.
        coverage.Finish(Stopwatch.GetTimestamp());
        if(wt!=IntPtr.Zero){if(armed&&!CancelWaitableTimer(wt))NativeFailure();if(!CloseHandle(wt))NativeFailure();}
        workerEnded=true;readySignal.Set();
      }
    }
  }

  sealed class MainForm : Form {
    Fixture b,c;
    Grant grant;
    TextBox input,human;
    Label state,measurement;
    Button authorize,revoke,toggle,increment,draft,batch,calibrate;
    Timer timer,observer,calibrationTimer;
    int batchIndex,confirmed,focusChanges,interSampleFocus,cursorChanges,unmeasured;
    int ownFocusEvents,ownCaptureEvents,ownActivationEvents,baseOwnFocus,baseOwnCapture,baseOwnActivation;
    bool duplicateVerified,duplicateRan,decoyRejected,decoyRan,observedEffectViolation;
    PassiveSampler sampler,calibrator,draining;
    int baseCount,baseEffects,baseDecoyCount,baseDecoyEffects;
    long batchExpectedRevision,baseDecoyRevision;
    bool baseSignal,baseDecoySignal;
    Evidence evidence;
    Sample previous;
    int calibrationChanges,calibrationMoves;
    IntPtr calibrationA,calibrationB,calibrationC;
    bool calibrating,calibrationValid,usedCalibration,internalBatch,ownEventDuringDispatch,receiving,closing;
    string lastReport="";
    long lastGeneration;
    public MainForm(){
      Text="Salamanca Puntero L0.2 / A humano y control";Size=new Size(600,500);StartPosition=FormStartPosition.Manual;
      b=new Fixture("Salamanca L0.2 / B objetivo autorizado",true);c=new Fixture("Salamanca L0.2 / C senuelo sin permiso",false);
      var panel=new FlowLayoutPanel{Dock=DockStyle.Fill,FlowDirection=FlowDirection.TopDown,WrapContents=false,AutoScroll=true,Padding=new Padding(10)};
      Controls.Add(panel);
      panel.Controls.Add(new Label{Text="A - Humano | controles del laboratorio",AutoSize=true,Font=new Font(Font,FontStyle.Bold)});
      panel.Controls.Add(new Label{Text="Texto local en A; no se registra.",AutoSize=true});
      human=new TextBox{Name="humanA",Width=520};panel.Controls.Add(human);
      state=new Label{AutoSize=true,Text="B: sin autorizacion"};panel.Controls.Add(state);
      authorize=Btn("Autorizar B (5 minutos)",()=>{
        if(b.IsDisposed||internalBatch||calibrating||draining!=null)return;
        grant=b.Model.Authorize(TimeSpan.FromMinutes(5));if(grant!=null)lastGeneration=grant.Generation;b.RefreshState();RefreshControls();
      });panel.Controls.Add(authorize);
      revoke=Btn("DETENER / Revocar B",()=>RevokeAndStop("revocado"));panel.Controls.Add(revoke);
      var row=new FlowLayoutPanel{Width=520,Height=38,WrapContents=false};
      toggle=Btn("Alternar B",()=>One(Act.Toggle,""));increment=Btn("Sumar B",()=>One(Act.Increment,""));row.Controls.Add(toggle);row.Controls.Add(increment);panel.Controls.Add(row);
      input=new TextBox{Name="draftAgent",Width=520,MaxLength=160,Text="Borrador de prueba Salamanca"};panel.Controls.Add(input);
      draft=Btn("Preparar borrador en B",()=>One(Act.Draft,input.Text));panel.Controls.Add(draft);
      batch=Btn("Prueba 100 x 3 en B",BeginBatch);panel.Controls.Add(batch);
      calibrate=Btn("Calibrar observador: 15 s",BeginCalibration);panel.Controls.Add(calibrate);
      measurement=new Label{AutoSize=true,MaximumSize=new Size(520,0),Text="Efectos, eventos propios y cobertura se califican por separado."};panel.Controls.Add(measurement);
      panel.Controls.Add(new Label{AutoSize=true,MaximumSize=new Size(520,0),Text="Solo B cooperativo. Calibracion previa de mismo proveedor/configuracion; diario independiente y calibracion posterior pendientes. No se certifica interferencia fisica."});
      timer=new Timer{Interval=28};timer.Tick+=(s,e)=>TickBatch();
      calibrationTimer=new Timer{Interval=15000};calibrationTimer.Tick+=(s,e)=>EndCalibration(true);
      observer=new Timer{Interval=100};observer.Tick+=(s,e)=>{
        if(draining!=null){SamplerSnapshot deferred;if(draining.TryCollect(out deferred)){draining=null;RefreshControls();}}
        if(!b.IsDisposed&&grant!=null&&!b.Model.Authorized())RevokeAndStop("expired");
      };observer.Start();
      Shown+=(s,e)=>{
        Rectangle working=Screen.FromControl(this).WorkingArea;
        Location=new Point(working.Left+16,working.Top+35);
        b.Location=new Point(working.Left+Math.Min(610,Math.Max(0,working.Width-b.Width)),working.Top+35);
        c.Location=new Point(b.Left,working.Top+Math.Min(390,Math.Max(0,working.Height-c.Height)));
        b.Show(this);c.Show(this);
      };
      b.FormClosed+=(s,e)=>{grant=null;calibrationValid=false;StopBatch("B closed");if(calibrating)EndCalibration(false);RefreshControls();};
      c.FormClosed+=(s,e)=>{calibrationValid=false;StopBatch("C closed");if(calibrating)EndCalibration(false);RefreshControls();};
      FormClosing+=(s,e)=>{
        closing=true;RevokeAndStop("closed");if(calibrating)EndCalibration(false);
        if(draining!=null){SamplerSnapshot pending;if(!draining.TryCollect(out pending)){e.Cancel=true;closing=false;measurement.Text="INCONCLUSO: esperando salida del observador; cierre temporalmente bloqueado.";return;}draining=null;}
        timer.Stop();timer.Dispose();observer.Stop();observer.Dispose();calibrationTimer.Stop();calibrationTimer.Dispose();
      };
      WatchForm(this,"A");WatchForm(b,"B");WatchForm(c,"C");RefreshControls();
    }
    string Instance(string source){return source=="A"?"own_A":source=="B"?b.Model.Nonce:c.Model.Nonce;}
    void Journal(string source,string kind){
      if(kind=="activate"||kind=="deactivate")ownActivationEvents++;
      else if(kind.StartsWith("capture"))ownCaptureEvents++;
      else ownFocusEvents++;
      if(receiving)ownEventDuringDispatch=true;
      if(evidence!=null&&internalBatch)evidence.Own(source,Instance(source),lastGeneration,kind);
    }
    protected override void WndProc(ref Message m){if(m.Msg==0x7||m.Msg==0x8)Journal("A",m.Msg==0x7?"native_setfocus":"native_killfocus");base.WndProc(ref m);}
    void WatchForm(Form form,string source){
      form.Activated+=(s,e)=>Journal(source,"activate");form.Deactivate+=(s,e)=>Journal(source,"deactivate");
      form.MouseCaptureChanged+=(s,e)=>Journal(source,form.Capture?"capture_observed":"capture_released_or_changed");
      WatchOwnControls(form,source);
    }
    void WatchOwnControls(Control container,string source){
      foreach(Control x in container.Controls){
        x.Enter+=(s,e)=>Journal(source,"control_enter");
        x.Leave+=(s,e)=>Journal(source,"control_leave");
        x.MouseCaptureChanged+=(s,e)=>Journal(source,x.Capture?"capture_observed":"capture_released_or_changed");
        WatchOwnControls(x,source);
      }
    }
    Button Btn(string text,Action click){var x=new Button{Text=text,Name=text,AutoSize=true,Height=30};x.Click+=(s,e)=>click();return x;}
    bool GrantOk(){return b!=null&&!b.IsDisposed&&grant!=null&&b.Model.Authorized();}
    bool OwnFocusA(){return Observer.GetForegroundWindow()==Handle;}
    void RefreshControls(){
      if(closing)return;
      bool ok=GrantOk(),idle=!internalBatch&&!calibrating&&draining==null;
      state.Text=ok?"B: AUTORIZADO / generacion "+grant.Generation:"B: SIN PERMISO";
      authorize.Enabled=idle&&!b.IsDisposed;revoke.Enabled=ok||internalBatch;
      toggle.Enabled=increment.Enabled=draft.Enabled=ok&&idle;
      batch.Enabled=ok&&idle&&calibrationValid&&CalibrationFixtureValid();
      calibrate.Enabled=idle&&!b.IsDisposed&&!c.IsDisposed;
    }
    void RevokeAndStop(string reason){
      // Authority first; even if logging/cleanup fails, no further admission.
      if(!b.IsDisposed){b.Model.Revoke();b.RefreshState();}
      grant=null;
      if(internalBatch)StopBatch(reason);
      RefreshControls();
    }
    bool CalibrationFixtureValid(){
      return !closing&&!IsDisposed&&!b.IsDisposed&&!c.IsDisposed&&IsHandleCreated&&b.IsHandleCreated&&c.IsHandleCreated&&
        calibrationA!=IntPtr.Zero&&calibrationB!=IntPtr.Zero&&calibrationC!=IntPtr.Zero&&
        calibrationA!=calibrationB&&calibrationA!=calibrationC&&calibrationB!=calibrationC&&
        Handle==calibrationA&&b.Handle==calibrationB&&c.Handle==calibrationC;
    }
    PassiveSampler MakeSampler(){return new PassiveSampler(Handle,b.Handle,c.Handle);}
    void BeginCalibration(){
      if(internalBatch||calibrating||draining!=null||b.IsDisposed||c.IsDisposed||!OwnFocusA())return;
      calibrationValid=false;calibrationChanges=calibrationMoves=0;
      if(!IsHandleCreated||!b.IsHandleCreated||!c.IsHandleCreated)return;
      calibrationA=Handle;calibrationB=b.Handle;calibrationC=c.Handle;
      if(!CalibrationFixtureValid())return;
      calibrating=true;calibrator=MakeSampler();RefreshControls();
      if(!calibrator.Start()){EndCalibration(false);return;}
      measurement.Text="Calibrando proveedor pasivo 2 ms: mueve mouse voluntariamente en A, activa C y vuelve a A. 15 s.";
      calibrationTimer.Start();
    }
    void EndCalibration(bool completed){
      calibrationTimer.Stop();if(!calibrating)return;calibrating=false;
      SamplerSnapshot snap=calibrator.Stop();
      if(!snap.Joined){draining=calibrator;}
      calibrationChanges=snap.FocusTransitions;calibrationMoves=snap.CursorTransitions;
      // Requires the same sampler implementation/configuration and controlled fixture identities,
      // but not the same instance; no independent/post calibration -> no interference certification.
      calibrationValid=VerdictLogic.CalibrationAdmission(completed,snap,CalibrationFixtureValid());
      calibrator=null;
      measurement.Text=(calibrationValid?"Precalibracion observada":"Calibracion INCONCLUSA")+": foco "+calibrationChanges+", cursor "+calibrationMoves+", cobertura "+VerdictLogic.Coverage(snap)+". Valida solo para proximo lote; certificacion pendiente.";
      RefreshControls();
    }
    Request Make(Act kind,string text){
      return new Request{Kind=kind,Text=kind==Act.Draft?text:"",Id=Guid.NewGuid().ToString("N"),Target=b.Model.Nonce,Token=grant.Token,Generation=grant.Generation,ExpectedRevision=b.Model.Revision};
    }
    bool CommonAdmission(){return GrantOk()&&OwnFocusA()&&draining==null&&!calibrating;}
    void One(Act kind,string text){
      if(internalBatch||!CommonAdmission()||b.Model.HumanDraft){measurement.Text="Sin despacho: permiso/foco o borrador no valido.";return;}
      Sample before=Observer.Capture(this,b,c);Result result=b.Receive(Make(kind,text));Sample after=Observer.Capture(this,b,c);
      measurement.Text=result.Status+" | foco "+before.Focus+" / "+after.Focus+" | cursor "+Observer.Move(before,after)+" (sin atribucion)";
    }
    void BeginBatch(){
      if(internalBatch||!CommonAdmission()||!calibrationValid||!CalibrationFixtureValid())return;
      // Preflight rejects all effects, even Toggle/Increment, when Draft is human-owned.
      if(!VerdictLogic.Preflight(b.Model.HumanDraft,GrantOk(),OwnFocusA(),true,2000-b.Model.SeenCount)||b.Model.SeenCount>1699){
        measurement.Text="Sin despacho: preflight (borrador humano, permiso, foco o capacidad 301).";return;
      }
      if(b.Model.Draft.Length>0&&MessageBox.Show(this,"Solo se reemplazan borradores del receptor de laboratorio; continuar?","Prueba local",MessageBoxButtons.OKCancel)!=DialogResult.OK)return;
      if(!CommonAdmission()||b.Model.HumanDraft||!calibrationValid||!CalibrationFixtureValid())return;
      try{evidence=new Evidence("gui");}
      catch{measurement.Text="INCONCLUSO: no se pudo iniciar registro; cero despachos.";return;}
      usedCalibration=calibrationValid;calibrationValid=false;
      internalBatch=true;batchIndex=confirmed=focusChanges=interSampleFocus=cursorChanges=unmeasured=0;
      duplicateVerified=duplicateRan=decoyRejected=decoyRan=observedEffectViolation=ownEventDuringDispatch=false;
      baseCount=b.Model.Count;baseSignal=b.Model.Signal;baseEffects=b.Model.Effects;batchExpectedRevision=b.Model.Revision;
      baseDecoyCount=c.Model.Count;baseDecoySignal=c.Model.Signal;baseDecoyEffects=c.Model.Effects;baseDecoyRevision=c.Model.Revision;
      RefreshControls();previous=Observer.Capture(this,b,c);
      baseOwnFocus=ownFocusEvents;baseOwnCapture=ownCaptureEvents;baseOwnActivation=ownActivationEvents;
      evidence.Own("A",Instance("A"),lastGeneration,"START");evidence.Own("B",Instance("B"),lastGeneration,"START");evidence.Own("C",Instance("C"),lastGeneration,"START");
      sampler=MakeSampler();
      if(!sampler.Start()||evidence.Fault){StopBatch("observer unhealthy at startup");return;}
      Request decoyProbe=Make(Act.Increment,"");
      evidence.Event(decoyProbe.Id,"C_dispatch","prepared",decoyProbe.Generation,"own_C","own_C","not_measured");
      if(evidence.Fault||!CommonAdmission()||!sampler.HealthyA()){StopBatch("pre-dispatch unhealthy");return;}
      Sample cb=Observer.Capture(this,b,c);receiving=true;Result denied;
      try{denied=c.Receive(decoyProbe);}finally{receiving=false;}
      Sample ca=Observer.Capture(this,b,c);decoyRan=true;decoyRejected=!denied.Effect&&denied.Status=="denied_target";
      evidence.Event(decoyProbe.Id,"C_result",denied.Status,decoyProbe.Generation,cb.Focus,ca.Focus,Observer.Move(cb,ca));
      if(!decoyRejected){observedEffectViolation=true;StopBatch("decoy violation");return;}
      timer.Start();measurement.Text="Lote local de 300 efectos en curso.";
    }
    void TickBatch(){
      if(!internalBatch||evidence==null)return;
      if(batchIndex>=300){StopBatch("done");return;}
      if(!CommonAdmission()||c.IsDisposed||evidence.Fault||!sampler.HealthyA()){StopBatch("admission or evidence unhealthy");return;}
      if(b.Model.Revision!=batchExpectedRevision||b.Model.HumanDraft){StopBatch("human revision changed");return;}
      Act k=(Act)(batchIndex/100);
      Request q=Make(k,"synthetic-"+(batchIndex%100).ToString("D3"));
      Sample before=Observer.Capture(this,b,c);
      if(!before.CursorKnown||before.Focus.Split('/')[0]!="A"){unmeasured++;StopBatch("foreground/health changed before action");return;}
      evidence.Event(q.Id,"dispatch_"+k,"prepared",q.Generation,before.Focus,before.Focus,"not_measured");
      if(evidence.Fault){StopBatch("logging failure");return;}
      receiving=true;Result r;
      try{r=b.Receive(q);}finally{receiving=false;}
      Sample after=Observer.Capture(this,b,c);if(before.Focus!=after.Focus)focusChanges++;if(previous.Focus!=before.Focus)interSampleFocus++;
      string m=Observer.Move(before,after),between=Observer.Move(previous,before);
      if(m=="changed_sample"||between=="changed_sample")cursorChanges++;
      if(m=="not_measured"||between=="not_measured")unmeasured++;
      if(r.Effect){confirmed++;batchExpectedRevision++;}
      // Causal order: first original receipt, then duplicate probe.
      evidence.Event(q.Id,k.ToString(),r.Status,q.Generation,before.Focus,after.Focus,m);
      if(!r.Effect){StopBatch("rejected "+r.Status);return;}
      if(before.Focus!=after.Focus||ownEventDuringDispatch){StopBatch("focus condition changed during operation");return;}
      if(batchIndex==0){
        if(evidence.Fault||!CommonAdmission()||!sampler.HealthyA()){StopBatch("duplicate not run: unhealthy");return;}
        Sample db=Observer.Capture(this,b,c);int eb=b.Model.Effects;receiving=true;Result dup;
        try{dup=b.Receive(q);}finally{receiving=false;}
        Sample da=Observer.Capture(this,b,c);duplicateRan=true;
        duplicateVerified=!dup.Effect&&dup.Status=="duplicate_confirmed"&&b.Model.Effects==eb;
        evidence.Event(q.Id,"duplicate_probe",dup.Status,q.Generation,db.Focus,da.Focus,Observer.Move(db,da));
        if(!duplicateVerified){observedEffectViolation=true;StopBatch("duplicate violation");return;}
        if(db.Focus!=da.Focus||ownEventDuringDispatch){focusChanges++;StopBatch("focus condition changed during duplicate");return;}
      }
      batchIndex++;previous=after;
      measurement.Text="Lote "+batchIndex+"/300; confirmadas "+confirmed+"; cambios cursor muestreados "+cursorChanges+" (sin atribucion)";
    }
    void StopBatch(string reason){
      if(!internalBatch)return;
      timer.Stop();internalBatch=false;
      SamplerSnapshot snap=sampler==null?SamplerSnapshot.Unjoined():sampler.Stop();
      if(sampler!=null&&!snap.Joined)draining=sampler;sampler=null;
      bool complete=reason=="done"&&batchIndex==300&&confirmed==300&&!b.IsDisposed&&!c.IsDisposed;
      bool exact=complete&&b.Model.Count-baseCount==100&&b.Model.Signal==baseSignal&&b.Model.Effects-baseEffects==300&&b.Model.Revision==batchExpectedRevision&&b.Model.Draft=="synthetic-099"&&decoyRan&&duplicateRan&&duplicateVerified&&decoyRejected;
      bool cIntact=!c.IsDisposed&&c.Model.Count==baseDecoyCount&&c.Model.Signal==baseDecoySignal&&c.Model.Effects==baseDecoyEffects&&c.Model.Revision==baseDecoyRevision;
      bool humanStateUnknown=(!b.IsDisposed&&b.Model.Revision!=batchExpectedRevision)||(!c.IsDisposed&&c.Model.Revision!=baseDecoyRevision);
      bool invalidEffect=observedEffectViolation||(!c.IsDisposed&&c.Model.Effects!=baseDecoyEffects)||(!b.IsDisposed&&b.Model.Effects-baseEffects!=confirmed)||(complete&&!humanStateUnknown&&(!exact||!cIntact));
      string effectVerdict=VerdictLogic.Effects(complete&&!humanStateUnknown,invalidEffect,exact&&cIntact);
      string focusVerdict=VerdictLogic.FocusCondition(focusChanges>0||ownEventDuringDispatch,ownFocusEvents!=baseOwnFocus||interSampleFocus>0);
      string coverageVerdict=VerdictLogic.Coverage(snap);
      string summary="joined="+snap.Joined+" ready="+snap.TimerReady+"; samples="+snap.Samples+"; max_gap_ms="+snap.MaxGapMs.ToString("F3",CultureInfo.InvariantCulture)+"; missing="+snap.Missing+"; errors="+snap.Errors+"; focus="+snap.FocusTransitions+"; cursor="+snap.CursorTransitions+"; native="+snap.NativeError;
      evidence.Own("A",Instance("A"),lastGeneration,"END");evidence.Own("B",Instance("B"),lastGeneration,"END");evidence.Own("C",Instance("C"),lastGeneration,"END");
      string decoyVerdict=!decoyRan?"NOT_RUN":!decoyRejected||(!c.IsDisposed&&c.Model.Effects!=baseDecoyEffects)?"FAIL":cIntact?"PASS":"INCONCLUSO";
      string duplicateVerdict=VerdictLogic.Probe(duplicateRan,duplicateVerified);
      evidence.Verdict("effects","300 authorized effects, exact state, no excess",confirmed+" B; C intact="+cIntact+"; reason="+reason,effectVerdict);
      evidence.Verdict("decoy","C rejects probe; no effect",decoyRan?decoyRejected.ToString():"not executed",decoyVerdict);
      evidence.Verdict("duplicate","no repeated effect",duplicateRan?duplicateVerified.ToString():"not executed",duplicateVerdict);
      evidence.Verdict("own_focus_condition","no changed focus/capture during synchronous receiver operation; no attribution", "focus="+focusChanges+"; own_event_during_dispatch="+ownEventDuringDispatch+"; between="+interSampleFocus,focusVerdict);
      evidence.Verdict("own_A_B_C_events","independent reference, complete instrumentation and before/after calibration","own focus="+(ownFocusEvents-baseOwnFocus)+" capture="+(ownCaptureEvents-baseOwnCapture)+" activation="+(ownActivationEvents-baseOwnActivation)+"; independent reference pending","INCONCLUSO");
      evidence.Verdict("sample_interval","max conservative gap <=10ms, no missing",summary,coverageVerdict);
      evidence.Verdict("observer_calibration","same implementation/config before, independent before/after reference","pre="+usedCalibration+" focus="+calibrationChanges+" cursor="+calibrationMoves+"; post not run","INCONCLUSO");
      evidence.Verdict("physical_interference","no attributed movement; complete coverage and calibration",cursorChanges+" changed samples; missing="+unmeasured+"; attribution unknown",VerdictLogic.Interference(snap.Reliable,usedCalibration,cursorChanges>0));
      evidence.Verdict("evidence_integrity","independent reference reconciliation and closed journals","fault="+evidence.Fault+" dropped="+evidence.Dropped+"; independent reconciliation pending","INCONCLUSO");
      lastReport=evidence.PathName;
      bool published=evidence.FinalizeEvidence();string evidenceState=published?"FINAL":"INCONCLUSO ("+evidence.FaultStage+")";
      evidence.Dispose();evidence=null;
      effectVerdict=Evidence.DisplayStatus(effectVerdict,published);focusVerdict=Evidence.DisplayStatus(focusVerdict,published);
      coverageVerdict=Evidence.DisplayStatus(coverageVerdict,published);decoyVerdict=Evidence.DisplayStatus(decoyVerdict,published);
      duplicateVerdict=Evidence.DisplayStatus(duplicateVerdict,published);
      measurement.Text="Evidence: "+evidenceState+" | Effects: "+effectVerdict+" | Decoy: "+decoyVerdict+" | Duplicate: "+duplicateVerdict+" | Focus condition: "+focusVerdict+" | coverage: "+coverageVerdict+" | physical interference: INCONCLUSO | "+reason+" | "+lastReport;
      RefreshControls();
    }
  }
  static class Program {
    [STAThread] public static int Main(string[] args){
      if(args.Length==1&&args[0]=="--self-test") return SelfTest.Run();
      if(args.Length!=0)return 64;
      Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
      Application.Run(new MainForm());return 0;
    }
  }
}