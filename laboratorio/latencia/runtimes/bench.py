import os,sys,subprocess,time,statistics,math,random,shutil,platform,json,hashlib,resource
from pathlib import Path
from collections import defaultdict
BASE=Path(__file__).resolve().parent
os.chdir(BASE)
RAND=random.Random(20261223)
N=3_000_000
CHART=[dict(id=i,score=(i*73)%10000,active=i%3!=0,label=f"tile_{i:04}") for i in range(2000)]
Path("fixture.json").write_text(json.dumps(CHART,separators=(",",":")),encoding="utf8")
Path("fixture.bin").write_bytes(bytes(range(256))*16384)
def cpu(n):
    x=1
    for _ in range(n):x=(1664525*x+1013904223)&0xffffffff
    return str(x)
expected={"noop":"ok","cpu 100000":cpu(100000),f"cpu {N}":cpu(N),"json":str(sum(r["id"]+r["score"] for r in CHART if r["active"])),"file":hashlib.sha256(Path("fixture.bin").read_bytes()).hexdigest(),"spawn":"bridge_ok"}
def cmdout(args):
    cp=subprocess.run(args,capture_output=True,text=True);return {"command":args,"status":cp.returncode,"stdout":cp.stdout.strip(),"stderr":cp.stderr.strip()}
env={"platform":platform.platform(),"machine":platform.machine(),"cpu_model":next((s.split(':',1)[1].strip() for s in Path('/proc/cpuinfo').read_text().splitlines() if s.startswith('model name')),'unknown'),"logical_cpu_affinity":len(os.sched_getaffinity(0)),"memory_kib":next(s for s in Path('/proc/meminfo').read_text().splitlines() if s.startswith('MemTotal:')),"random_seed":20261223,"fixture_json_bytes":Path('fixture.json').stat().st_size,"fixture_binary_bytes":Path('fixture.bin').stat().st_size,"python":sys.version}
tool_versions={}
for name,args in {"python":[sys.executable,"--version"],"node":["node","--version"],"bun":["bun","--version"],"c":["gcc","--version"],"go":["go","version"],"rust":["rustc","--version"],"swift":["swift","--version"],"csharp":["dotnet","--version"],"powershell":["pwsh","--version"]}.items():
    tool_versions[name]=cmdout(args) if shutil.which(args[0]) else {"unavailable":True}
builds=[]
probe_path=BASE/"cold_probe"
def build(args):
    begin=time.perf_counter_ns()
    result=cmdout(args)
    result["wall_ms"]=(time.perf_counter_ns()-begin)/1e6
    builds.append(result)
    if result["status"]:raise RuntimeError(result)
if shutil.which("gcc"):
    for _ in range(3):build(["gcc","-O3","-std=c11","worker.c","-lcrypto","-o","worker_c"])
if tool_versions["go"].get("status")==0 and tool_versions["go"].get("stdout","").startswith("go version go"):
    for _ in range(3):build(["go","build","-o","worker_go","worker.go"])
probe_build=cmdout(["gcc","-O2","-std=c11","cold_probe.c","-o","cold_probe"])
if probe_build["status"]:raise RuntimeError(probe_build)
workers={"python":[sys.executable,"worker.py"]}
if shutil.which("node"):workers["node"]=[shutil.which("node"),"worker.mjs"]
if shutil.which("gcc"):workers["c"]=[str(BASE/"worker_c")]
if tool_versions["go"].get("status")==0 and tool_versions["go"].get("stdout","").startswith("go version go"):workers["go"]=[str(BASE/"worker_go")]
def metrics(ru):
    return {"cpu_user_ms":ru.ru_utime*1000,"cpu_system_ms":ru.ru_stime*1000,"peak_rss_kib":ru.ru_maxrss,"fs_in_blocks":ru.ru_inblock,"fs_out_blocks":ru.ru_oublock,"ctx_vol":ru.ru_nvcsw,"ctx_invol":ru.ru_nivcsw}
def launch(args,interactive=False):
    rd,wr=os.pipe()
    if interactive:in_rd,in_wr=os.pipe()
    else:in_rd=os.open('/dev/null',os.O_RDONLY);in_wr=None
    fa=[(os.POSIX_SPAWN_DUP2,wr,1),(os.POSIX_SPAWN_DUP2,in_rd,0),(os.POSIX_SPAWN_CLOSE,rd),(os.POSIX_SPAWN_CLOSE,wr),(os.POSIX_SPAWN_CLOSE,in_rd)]
    if interactive:fa.append((os.POSIX_SPAWN_CLOSE,in_wr))
    begin=time.perf_counter_ns()
    pid=os.posix_spawnp(args[0],args,os.environ,file_actions=fa)
    os.close(wr);os.close(in_rd)
    return pid,os.fdopen(rd,"r",encoding="utf8"),os.fdopen(in_wr,"w",encoding="utf8",buffering=1) if interactive else None,begin
def check(output,op):
    if output.strip()!=expected[op]:raise RuntimeError((op,output,expected[op]))
def cold_one(name,op):
    cp=subprocess.run([str(probe_path)]+workers[name]+op.split(),capture_output=True,text=True)
    if cp.returncode:raise RuntimeError((name,op,cp.returncode,cp.stdout,cp.stderr))
    out,meta=cp.stdout.strip().rsplit("\n",1)
    check(out,op)
    tag,wall,user,sys,rss,ib,ob,ctxv,ctxi=meta.split()
    assert tag=="METRICS"
    return {"runtime":name,"op":op,"wall_ms":float(wall),"result":out.strip(),"cpu_user_ms":float(user),"cpu_system_ms":float(sys),"peak_rss_kib":int(rss),"fs_in_blocks":int(ib),"fs_out_blocks":int(ob),"ctx_vol":int(ctxv),"ctx_invol":int(ctxi)}
def proc_mem(pid):
    status=Path(f"/proc/{pid}/status").read_text()
    return {k:int(next(s for s in status.splitlines() if s.startswith(k+':')).split()[1]) for k in ['VmRSS','VmHWM']}
def proc_cpu(pid):
    data=Path(f"/proc/{pid}/stat").read_text().rsplit(')',1)[1].split()
    return (int(data[11])+int(data[12])+int(data[13])+int(data[14]))*1000/os.sysconf('SC_CLK_TCK')
cold=[]
cold_ops=["noop","cpu 100000",f"cpu {N}","json","file","spawn"]
# Randomized sequential cross-runtime tasks; fresh process, OS caches not flushed.
for i in range(21):
    jobs=[(name,op) for name in workers for op in cold_ops if not(name=='c' and op=='json')]
    RAND.shuffle(jobs)
    for name,op in jobs:cold.append(cold_one(name,op))
print("cold complete",file=sys.stderr,flush=True)
warm=[];servers={};warm_proc={}
try:
    for name,cmd in workers.items():
        pid,r,w,begin=launch(cmd+["serve"],interactive=True)
        if r.readline().strip()!="ready":raise RuntimeError((name,"not ready"))
        servers[name]=(pid,r,w)
        warm_proc[name]={"ready_ms":(time.perf_counter_ns()-begin)/1e6,"rss_ready_kib":proc_mem(pid)["VmRSS"]}
    def request(name,op,record):
        pid,r,w=servers[name]
        start=time.perf_counter_ns();w.write(op+'\n');w.flush();out=r.readline();end=time.perf_counter_ns()
        check(out,op)
        if record:warm.append({"runtime":name,"op":op,"wall_ms":(end-start)/1e6,"result":out.strip()})
    warm_ops=["noop","cpu 100000",f"cpu {N}","json","file","spawn"]
    for i in range(5):
        for name in workers:
            for op in warm_ops:
                if name!='c' or op!='json':request(name,op,False)
    # Measure per-op process CPU by /proc delta over a contiguous set; 10-ms ticks.
    # Cross-runtime ordering randomized to reduce drift; no concurrent benchmark jobs.
    jobs=[(name,op) for name in workers for op in warm_ops if name!='c' or op!='json']
    warm_cpu=defaultdict(float)
    for k,round_n in enumerate([7,7,7,7,7,6]):
        RAND.shuffle(jobs)
        for name,op in jobs:
            pid,_,_=servers[name];before=proc_cpu(pid)
            for j in range(round_n):request(name,op,True)
            after=proc_cpu(pid)
            warm_cpu[(name,op)]+=after-before
    for (name,op),cpu_ms in warm_cpu.items():
        warm_proc[name].setdefault("per_op_cpu_ms",{})[op]=round(cpu_ms/41,4)
finally:
    for name,(pid,r,w) in servers.items():
        warm_proc[name]["rss_final_kib"]=proc_mem(pid)
        w.write("quit\n");w.close();r.close()
        _,st,ru=os.wait4(pid,0)
        warm_proc[name]["resource_totals_including_startup_warmups"]=metrics(ru)
        if st:raise RuntimeError((name,st))
def q(xs,p):return sorted(xs)[max(0,math.ceil(len(xs)*p)-1)]
def summarize(rows):
    groups=defaultdict(list)
    for r in rows:groups[(r["runtime"],r["op"])].append(r)
    return {name:{op:{"n":len(rs),"p50_ms":round(statistics.median(r["wall_ms"] for r in rs),4),"p95_ms":round(q([r["wall_ms"] for r in rs],.95),4),**({"median_peak_rss_kib":statistics.median(r["peak_rss_kib"] for r in rs),"median_cpu_ms":round(statistics.median(r["cpu_user_ms"]+r["cpu_system_ms"] for r in rs),4)} if "peak_rss_kib" in rs[0] else {})} for (rn,op),rs in groups.items() if rn==name} for name in workers}
env["v8_version"]=cmdout(["node","-p","process.versions.v8"])["stdout"] if shutil.which("node") else None
env["openssl_version"]=cmdout(["openssl","version"])["stdout"] if shutil.which("openssl") else None
report={"environment":env,"tool_versions":tool_versions,"builds":builds,"expected":expected,"cold":summarize(cold),"warm":summarize(warm),"warm_process":warm_proc}
Path("raw_results.json").write_text(json.dumps({"report":report,"cold_samples":cold,"warm_samples":warm},indent=2))
Path("summary.json").write_text(json.dumps(report,indent=2))
print(json.dumps(report,indent=2))
