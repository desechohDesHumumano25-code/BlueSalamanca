"""Linux/POSIX synthetic IPC benchmark. No network, screen, input or external effects."""
import json, math, multiprocessing as mp, os, platform, random, resource, sys, time
from multiprocessing.connection import wait
from collections import Counter

ns = time.monotonic_ns
MS = 1_000_000
TICK = 250 * MS
FRAME_TTL = 1000 * MS
TARGET = "fixture"
GEN = 1
CAP = 4096

class Gate:
    def __init__(self, deadline):
        self.deadline = deadline
        self.seen = {}
        self.stopped = False

    def accept(self, f, at):
        if self.stopped: return "stop"
        if at >= self.deadline: return "expired"
        if not isinstance(f, list) or len(f) != 5: return "shape"
        target, gen, seq, capture, value = f
        if target != TARGET or type(gen) is not int or gen != GEN: return "wrong_scope"
        if any(type(n) is not int for n in (seq, capture, value)) or seq < 0: return "shape"
        if capture > at or at - capture > FRAME_TTL: return "stale"
        if seq in self.seen:
            return "duplicate" if self.seen[seq] == (capture, value) else "conflict"
        if len(self.seen) >= CAP: return "cap"
        self.seen[seq] = capture, value  # Sole simulated effect: one in-memory entry.
        return "accepted"

def recv_loop(mode, data, ctl, out, lifetime, idle):
    # Single owner of state, separate high-priority control pipe:
    # STOP linearizes on RECEIPT, never retroactively cancels a committed entry.
    start = ns(); gate = Gate(start+lifetime); idle_at = start+idle
    tick_at = start+TICK; wakes = 0; samples=[]; counts=Counter()
    cpu0=time.process_time(); r0=resource.getrusage(resource.RUSAGE_SELF)
    out.send("ready")
    stop_reason = None
    inputs = [ctl, data] if mode=="event" else [ctl]
    while not stop_reason:
        now=ns()
        if now >= min(gate.deadline,idle_at):
            stop_reason="ttl" if gate.deadline <= idle_at else "idle"; break
        wake_at=min(gate.deadline,idle_at,tick_at if mode=="poll" else gate.deadline)
        ready=wait(inputs, max(0,(wake_at-now)/1e9)); wakes+=1
        # Bound batch, recheck STOP even within a burst. FIFO for data; no spin.
        if ctl in ready: gate.stopped=True; stop_reason="stop"; break
        if mode=="poll" and ns()<tick_at: continue
        if mode=="poll": tick_at+=TICK*(1+max(0,ns()-tick_at)//TICK)
        for _ in range(256):
            if ctl.poll(): gate.stopped=True; stop_reason="stop"; break
            if ns()>=min(gate.deadline,idle_at): break
            if not data.poll(): break
            frame=data.recv_bytes(512)
            if frame==b"END": stop_reason="end"; break
            f=json.loads(frame)
            if ctl.poll(): gate.stopped=True; stop_reason="stop"; break
            moment=ns(); outcome=gate.accept(f,moment); counts[outcome]+=1
            if outcome=="accepted":
                idle_at=moment+idle
                samples.append((f[2], f[4], ns()-f[3]))
    rr=resource.getrusage(resource.RUSAGE_SELF)
    out.send(dict(mode=mode,reason=stop_reason,counts=dict(counts),events=samples,
                  cpu_ms=round((time.process_time()-cpu0)*1000,4),wall_ms=round((ns()-start)/MS,4),
                  peak_rss_mib=round(rr.ru_maxrss/1024,3),wait_returns=wakes,
                  voluntary_cs=rr.ru_nvcsw-r0.ru_nvcsw,involuntary_cs=rr.ru_nivcsw-r0.ru_nivcsw))

def drive(mode, feed, lifetime=8_000*MS, idle=1_250*MS):
    ctx=mp.get_context("fork")
    data,tx=ctx.Pipe(False); ctl,stop=ctx.Pipe(False); rx,out=ctx.Pipe(False)
    p=ctx.Process(target=recv_loop,args=(mode,data,ctl,out,lifetime,idle))
    try:
        p.start()
        for conn in (data,ctl,out): conn.close()
        if not rx.poll(5) or rx.recv()!="ready": raise RuntimeError("not ready")
        cpu0=time.process_time()
        feed(tx,stop)
        send_cpu_ms=(time.process_time()-cpu0)*1000
        if not rx.poll(10): raise TimeoutError("no receiver report")
        result=rx.recv(); p.join(2)
        if p.exitcode!=0: raise RuntimeError("worker did not exit cleanly")
        result["source_cpu_ms"]=round(send_cpu_ms,4); return result
    finally:
        if p.pid is not None and p.is_alive(): p.terminate(); p.join(2)
        for conn in (data,tx,ctl,stop,rx,out): conn.close()

def wire(seq, captured, value=None):
    return json.dumps([TARGET,GEN,seq,captured,seq if value is None else value],
                      separators=(",",":")).encode("ascii")

def selftest():
    import unittest
    class Guards(unittest.TestCase):
        def test_frame(self):
            at=4*FRAME_TTL; g=Gate(at+FRAME_TTL)
            base=[TARGET,GEN,1,at,7]
            self.assertEqual(g.accept(base,at),"accepted")
            self.assertEqual(g.accept(base,at),"duplicate")
            self.assertEqual(g.accept(base[:-1]+[8],at),"conflict")
            for f,status in [([TARGET,GEN,2,at-FRAME_TTL-1,0],"stale"),
                  ([TARGET,GEN,2,at+1,0],"stale"),(["other",GEN,2,at,0],"wrong_scope"),
                  ([TARGET,GEN+1,2,at,0],"wrong_scope"),([TARGET,GEN,False,at,0],"shape")]:
                self.assertEqual(g.accept(f,at),status)
            self.assertEqual(g.accept([TARGET,GEN,2,at-FRAME_TTL,0],at),"accepted")
            self.assertEqual(g.accept(base,g.deadline),"expired")
            g.stopped=True; self.assertEqual(g.accept(base,at),"stop")
            self.assertEqual(len(g.seen),2)
        def test_cap(self):
            g=Gate(100)
            for i in range(CAP): self.assertEqual(g.accept([TARGET,GEN,i,1,0],2),"accepted")
            self.assertEqual(g.accept([TARGET,GEN,CAP,1,0],2),"cap")
        def test_receive_both(self):
            def feed(tx,stop):
                at=ns(); frame=wire(1,at)
                for f in [frame,frame,wire(1,at,9),wire(2,at-2*FRAME_TTL),b"END"]: tx.send_bytes(f)
            for mode in ("event","poll"):
                r=drive(mode,feed)
                self.assertEqual(r["counts"],dict(accepted=1,duplicate=1,conflict=1,stale=1))
        def test_stop(self):
            # All 30 frames are sent AFTER STOP. No claim about pre-receipt effects.
            def feed(tx,stop):
                stop.send_bytes(b"STOP")
                for i in range(30):
                    try: tx.send_bytes(wire(i,ns()))
                    except BrokenPipeError: break  # Receiver already exited on STOP.
            for mode in ("event","poll"):
                r=drive(mode,feed); self.assertEqual((r["reason"],r["events"]),("stop",[]))
        def test_expiry(self):
            for mode in ("event","poll"):
                for lifetime,idle,expected in [(50,200,"ttl"),(200,50,"idle")]:
                    r=drive(mode,lambda a,b:None,lifetime*MS,idle*MS)
                    self.assertEqual(r["reason"],expected)
    result=unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(Guards))
    if not result.wasSuccessful(): raise SystemExit(1)

def bench():
    # Paired traces at ~100 frames/s. Two orders per pair-set counterbalance first/second.
    plan=[(mode,814+block) for block in range(4) for mode in
          (("poll","event") if block%2==0 else ("event","poll"))]
    runs=[]
    for mode,seed in plan:
        rng=random.Random(seed)
        arrival=sorted(rng.randrange(0,4_000*MS) for _ in range(400))
        def feed(tx,stop):
            start=ns()
            for i,offset in enumerate(arrival):
                delay=(start+offset-ns())/1e9
                if delay>0: time.sleep(delay)  # Replays source arrivals, not a receiver readiness heuristic.
                tx.send_bytes(wire(i,ns()))
            tx.send_bytes(b"END")
        r=drive(mode,feed)
        if r["reason"]!="end" or r["counts"]!={"accepted":400} or [(i,v) for i,v,_ in r["events"]]!=[(i,i) for i in range(400)]:
            raise RuntimeError("output mismatch or sample dropped")
        r["seed"]=seed; runs.append(r)
    summary={}
    for mode in ("poll","event"):
        rows=[r for r in runs if r["mode"]==mode]
        times=sorted(ns0/MS for r in rows for _,_,ns0 in r["events"])
        aggregate=lambda k: round(sum(r[k] for r in rows),4)
        summary[mode]={"n":len(times),**{f"p{p}_ms":round(times[math.ceil(p*len(times)/100)-1],6) for p in (50,95,99)},
                "receiver_cpu_ms":aggregate("cpu_ms"),"source_cpu_ms":aggregate("source_cpu_ms"),"wall_ms":aggregate("wall_ms"),
                "max_receiver_rss_mib":max(r["peak_rss_mib"] for r in rows),"wait_returns":aggregate("wait_returns"),
                "voluntary_cs":aggregate("voluntary_cs"),"involuntary_cs":aggregate("involuntary_cs")}
    return dict(python=sys.version.split()[0],platform=platform.platform(),clock="monotonic_ns same host",
                quantiles="nearest rank, pooled by mode, n=1600",summary=summary,runs=runs)
if __name__=="__main__":
    if sys.argv[1:]==["--test"]: selftest()
    elif not sys.argv[1:]: print(json.dumps(bench(),separators=(",",":")))
    else: raise SystemExit("Usage: python3 ipc_bench.py [--test]")
