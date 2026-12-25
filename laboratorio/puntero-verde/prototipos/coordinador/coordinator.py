"""Salamanca Coordinador V2. Local deterministic transport lab. No network."""
from __future__ import annotations
import argparse, hashlib, json, re, sqlite3, time, uuid, sys, os
from contextlib import contextmanager
from pathlib import Path

ROOT = Path(__file__).resolve().parent
TERMINAL = {"completed", "cancelled", "rejected", "failed", "changes_requested"}
class LabError(RuntimeError): pass

def stable(x):
    return json.dumps(x, sort_keys=True, separators=(",", ":"), ensure_ascii=True)
def digest(x):
    return hashlib.sha256(stable(x).encode("utf-8")).hexdigest()
def ident(s):
    if not isinstance(s,str) or not re.fullmatch(r"[a-zA-Z0-9_:-]{1,90}",s):
        raise LabError("invalid_id")
    return s
def connect(path):
    c=sqlite3.connect(str(path),isolation_level=None,timeout=5)
    c.row_factory=sqlite3.Row
    c.execute("PRAGMA foreign_keys=ON")
    # This machine has SQLite 3.37.2; conservatively avoid WAL until updated/tested.
    assert c.execute("PRAGMA journal_mode=DELETE").fetchone()[0].lower()=="delete"
    c.execute("PRAGMA synchronous=FULL")
    c.execute("PRAGMA busy_timeout=5000")
    return c

@contextmanager
def transaction(c):
    c.execute("BEGIN IMMEDIATE")
    try:
        yield
        c.commit()
    except BaseException:
        c.rollback()
        raise

class StubTransport:
    """Separate durable fake provider. No HTTP, mail, real model or credentials."""
    def __init__(self,path):
        self.conn=connect(path)
        self.conn.executescript("""
        CREATE TABLE IF NOT EXISTS destination_fences(
          idem TEXT PRIMARY KEY, max_fence INTEGER NOT NULL, payload_hash TEXT NOT NULL);
        CREATE TABLE IF NOT EXISTS calls(
          seq INTEGER PRIMARY KEY AUTOINCREMENT, idem TEXT NOT NULL, fence INTEGER NOT NULL,
          outcome TEXT NOT NULL, effect INTEGER NOT NULL CHECK(effect IN (0,1)));
        CREATE UNIQUE INDEX IF NOT EXISTS once_effect ON calls(idem) WHERE effect=1;
        """)
    def count(self): return self.conn.execute("SELECT count(*) FROM calls").fetchone()[0]
    def effects(self): return self.conn.execute("SELECT count(*) FROM calls WHERE effect=1").fetchone()[0]
    def register_attempt(self,envelope):
        """Destination-side fence registration, simulated as an atomic gate."""
        with transaction(self.conn):
            r=self.conn.execute("SELECT * FROM destination_fences WHERE idem=?",(envelope["idem"],)).fetchone()
            if r and (r["payload_hash"]!=envelope["payload_hash"] or r["max_fence"]>envelope["fence"]):
                raise LabError("destination_fence_or_payload_rejected")
            self.conn.execute("""INSERT INTO destination_fences VALUES(?,?,?)
                ON CONFLICT(idem) DO UPDATE SET max_fence=excluded.max_fence
                WHERE excluded.max_fence>=destination_fences.max_fence""",
                (envelope["idem"],envelope["fence"],envelope["payload_hash"]))
    def send(self,envelope,mode):
        if mode not in ("accepted","429","unknown_effect","unknown_no_effect","not_sent","crash_before_receipt"):
            raise LabError("invalid_stub_mode")
        effect=int(mode in ("accepted","unknown_effect","crash_before_receipt"))
        with transaction(self.conn):
            r=self.conn.execute("SELECT * FROM destination_fences WHERE idem=?",(envelope["idem"],)).fetchone()
            if not r or r["payload_hash"]!=envelope["payload_hash"] or r["max_fence"]!=envelope["fence"]:
                raise LabError("destination_fence_or_payload_rejected")
            self.conn.execute("INSERT INTO calls(idem,fence,outcome,effect) VALUES(?,?,?,?)",
                (envelope["idem"],envelope["fence"],mode,effect))
        if mode=="crash_before_receipt": os._exit(73)
        if mode.startswith("unknown"):
            return {"status":"unknown"}
        if mode=="429": return {"status":"429","retry_after":30}
        if mode=="accepted": return {"status":"accepted","handle":"stub:"+envelope["idem"],
                                     "idem":envelope["idem"],"fence":envelope["fence"],"payload_hash":envelope["payload_hash"]}
        return {"status":"not_sent"}
    def close(self): self.conn.close()

class Coordinator:
    def __init__(self,path,clock=time.time):
        self.c=connect(path)
        self.clock=clock
        self.c.executescript("""
        CREATE TABLE IF NOT EXISTS meta(id INTEGER PRIMARY KEY CHECK(id=1), fence INTEGER NOT NULL);
        INSERT OR IGNORE INTO meta VALUES(1,0);
        CREATE TABLE IF NOT EXISTS agents(id TEXT PRIMARY KEY, kind TEXT NOT NULL CHECK(kind IN ('worker','reviewer')));
        CREATE TABLE IF NOT EXISTS grants(
          id TEXT PRIMARY KEY, actor TEXT NOT NULL REFERENCES agents(id), scope TEXT NOT NULL,
          expiration REAL NOT NULL, revoked INTEGER NOT NULL DEFAULT 0 CHECK(revoked IN (0,1)));
        CREATE TABLE IF NOT EXISTS budgets(
          model TEXT PRIMARY KEY, capacity INTEGER NOT NULL CHECK(capacity>=0),
          used INTEGER NOT NULL DEFAULT 0 CHECK(used>=0), reserved INTEGER NOT NULL DEFAULT 0 CHECK(reserved>=0),
          cool_until REAL NOT NULL DEFAULT 0, CHECK(used+reserved<=capacity));
        CREATE TABLE IF NOT EXISTS tasks(
          id TEXT PRIMARY KEY, idem TEXT UNIQUE NOT NULL, payload_hash TEXT NOT NULL,
          grant_id TEXT NOT NULL REFERENCES grants(id), model TEXT NOT NULL REFERENCES budgets(model),
          units INTEGER NOT NULL CHECK(units>0), needs_review INTEGER NOT NULL CHECK(needs_review IN (0,1)),
          status TEXT NOT NULL CHECK(status IN ('queued','claimed','sending','waiting_result','waiting_quota','unknown',
          'pending_review','completed','cancelled','rejected','failed','changes_requested')),
          fence INTEGER NOT NULL DEFAULT 0, lease_until REAL, deadline REAL NOT NULL,
          actor TEXT REFERENCES agents(id), reviewer TEXT REFERENCES agents(id), result_hash TEXT,
          reservation TEXT NOT NULL DEFAULT 'none' CHECK(reservation IN ('none','held','settled')),
          created REAL NOT NULL);
        CREATE TABLE IF NOT EXISTS outbox(
          task_id TEXT PRIMARY KEY REFERENCES tasks(id), idem TEXT UNIQUE NOT NULL,
          state TEXT NOT NULL CHECK(state IN ('queued','claimed','sending','accepted','unknown','final')),
          fence INTEGER NOT NULL DEFAULT 0, provider_handle TEXT);
        CREATE TABLE IF NOT EXISTS inbox(
          message_id TEXT PRIMARY KEY, fingerprint TEXT NOT NULL, disposition TEXT NOT NULL);
        CREATE TABLE IF NOT EXISTS evidence(
          seq INTEGER PRIMARY KEY AUTOINCREMENT, task_id TEXT NOT NULL, fence INTEGER NOT NULL,
          message_id TEXT NOT NULL, reason TEXT NOT NULL, data_hash TEXT NOT NULL, ts REAL NOT NULL);
        CREATE TABLE IF NOT EXISTS reviews(task_id TEXT PRIMARY KEY REFERENCES tasks(id),
          reviewer TEXT NOT NULL REFERENCES agents(id), verdict TEXT NOT NULL,
          payload_hash TEXT NOT NULL, result_hash TEXT NOT NULL);
        CREATE TRIGGER IF NOT EXISTS immutable_task_payload BEFORE UPDATE OF payload_hash,idem,grant_id,model,units,needs_review ON tasks
        WHEN NEW.payload_hash!=OLD.payload_hash OR NEW.idem!=OLD.idem OR NEW.grant_id!=OLD.grant_id
          OR NEW.model!=OLD.model OR NEW.units!=OLD.units OR NEW.needs_review!=OLD.needs_review
        BEGIN SELECT RAISE(ABORT,'immutable_task_payload'); END;
        CREATE TRIGGER IF NOT EXISTS immutable_result_after_set BEFORE UPDATE OF result_hash ON tasks
        WHEN OLD.result_hash IS NOT NULL AND NEW.result_hash IS NOT OLD.result_hash
        BEGIN SELECT RAISE(ABORT,'immutable_result'); END;
        """)
    def close(self): self.c.close()
    def row(self,tid):
        t=self.c.execute("SELECT * FROM tasks WHERE id=?",(tid,)).fetchone()
        if t is None: raise LabError("missing_task")
        return dict(t)
    def outbox(self,tid):
        return dict(self.c.execute("SELECT * FROM outbox WHERE task_id=?",(tid,)).fetchone())
    def budget(self,model):
        return dict(self.c.execute("SELECT * FROM budgets WHERE model=?",(model,)).fetchone())
    def register(self,actor,kind):
        ident(actor)
        if kind not in ("worker","reviewer"): raise LabError("invalid_role")
        with transaction(self.c):
            self.c.execute("INSERT INTO agents VALUES(?,?)",(actor,kind))
    def add_budget(self,model,capacity):
        ident(model)
        if type(capacity)!=int or capacity<0: raise LabError("invalid_capacity")
        with transaction(self.c):
            self.c.execute("INSERT INTO budgets(model,capacity) VALUES(?,?)",(model,capacity))
    def grant(self,gid,actor,scope,ttl):
        ident(gid); ident(actor)
        if scope not in ("dispatch","review") or not 0<ttl<=3600: raise LabError("invalid_grant")
        with transaction(self.c):
            a=self.c.execute("SELECT kind FROM agents WHERE id=?",(actor,)).fetchone()
            if not a or a[0]!=("worker" if scope=="dispatch" else "reviewer"):
                raise LabError("wrong_role")
            self.c.execute("INSERT INTO grants(id,actor,scope,expiration) VALUES(?,?,?,?)",
                          (gid,actor,scope,self.clock()+ttl))
    def valid(self,gid,scope,actor=None):
        g=self.c.execute("SELECT * FROM grants WHERE id=?",(gid,)).fetchone()
        return bool(g and not g["revoked"] and g["scope"]==scope
                    and (actor is None or actor==g["actor"]) and self.clock()<g["expiration"])
    def fence(self):
        self.c.execute("UPDATE meta SET fence=fence+1 WHERE id=1")
        return self.c.execute("SELECT fence FROM meta WHERE id=1").fetchone()[0]
    def enqueue(self,idem,gid,model,units,synthetic_payload,review=True,deadline_seconds=120):
        ident(idem); ident(gid); ident(model)
        if type(units)!=int or units<=0 or not 0<deadline_seconds<=3600: raise LabError("invalid_task")
        fp=digest([gid,model,units,synthetic_payload,bool(review),deadline_seconds])
        with transaction(self.c):
            prior=self.c.execute("SELECT id,payload_hash FROM tasks WHERE idem=?",(idem,)).fetchone()
            if prior:
                if prior["payload_hash"]!=fp: raise LabError("idempotency_conflict")
                return prior["id"]
            if not self.valid(gid,"dispatch"): raise LabError("permission_expired")
            if not self.c.execute("SELECT 1 FROM budgets WHERE model=?",(model,)).fetchone():
                raise LabError("unknown_budget")
            tid=uuid.uuid4().hex
            self.c.execute("""INSERT INTO tasks(id,idem,payload_hash,grant_id,model,units,needs_review,status,
                deadline,created) VALUES(?,?,?,?,?,?,?,'queued',?,?)""",
                (tid,idem,fp,gid,model,units,int(bool(review)),self.clock()+deadline_seconds,self.clock()))
            self.c.execute("INSERT INTO outbox(task_id,idem,state) VALUES(?,?,'queued')",(tid,idem))
            return tid
    def transition(self,tid,task_state,out_state):
        self.c.execute("UPDATE tasks SET status=? WHERE id=?",(task_state,tid))
        self.c.execute("UPDATE outbox SET state=? WHERE task_id=?",(out_state,tid))
    def settle(self,t,consume):
        if t["reservation"]=="held":
            self.c.execute("UPDATE budgets SET reserved=reserved-?,used=used+? WHERE model=?",
                           (t["units"],t["units"] if consume else 0,t["model"]))
            self.c.execute("UPDATE tasks SET reservation=? WHERE id=?",("settled" if consume else "none",t["id"]))
    def permission_ok(self,t):
        return self.clock()<t["deadline"] and self.valid(t["grant_id"],"dispatch",t["actor"])
    def evidence(self,tid,fence,msg,reason,data):
        self.c.execute("INSERT INTO evidence(task_id,fence,message_id,reason,data_hash,ts) VALUES(?,?,?,?,?,?)",
                       (tid,fence,msg,reason,digest(data),self.clock()))
    def stop_locked(self,t,state):
        # Already-dispatched effects cannot be undone. Keep usage conservative.
        self.settle(t,t["status"] in ("sending","waiting_result","unknown","pending_review"))
        self.transition(t["id"],state,"unknown" if t["status"] in ("sending","unknown") else "final")
        self.c.execute("UPDATE tasks SET lease_until=NULL WHERE id=?",(t["id"],))
    def revoke(self,gid):
        with transaction(self.c):
            self.c.execute("UPDATE grants SET revoked=1 WHERE id=?",(gid,))
            for r in self.c.execute("SELECT * FROM tasks WHERE grant_id=?",(gid,)).fetchall():
                t=dict(r)
                if t["status"] not in TERMINAL:
                    self.stop_locked(t,"rejected")
    def cancel(self,tid):
        with transaction(self.c):
            t=self.row(tid)
            if t["status"] not in TERMINAL: self.stop_locked(t,"cancelled")
    def recover_locked(self):
        rows=self.c.execute("SELECT * FROM tasks WHERE status NOT IN ('completed','cancelled','rejected','failed','changes_requested')").fetchall()
        for r in rows:
            t=dict(r)
            if not self.permission_ok(t):
                self.stop_locked(t,"rejected"); continue
            if t["lease_until"] is not None and self.clock()>=t["lease_until"]:
                if t["status"]=="claimed":
                    self.settle(t,False)
                    self.transition(t["id"],"queued","queued")
                    self.c.execute("UPDATE tasks SET actor=NULL,lease_until=NULL WHERE id=?",(t["id"],))
                elif t["status"]=="sending":
                    self.settle(t,True)
                    self.transition(t["id"],"unknown","unknown")
                    self.c.execute("UPDATE tasks SET lease_until=NULL WHERE id=?",(t["id"],))
    def recover(self):
        with transaction(self.c): self.recover_locked()
    def claim(self,tid,actor,ttl=10):
        ident(actor)
        if not 0<ttl<=60: raise LabError("invalid_lease")
        with transaction(self.c):
            self.recover_locked()
            t=self.row(tid)
            if t["status"] not in ("queued","waiting_quota"): return None
            if not self.valid(t["grant_id"],"dispatch",actor): return None
            b=self.budget(t["model"])
            if self.clock()<b["cool_until"] or b["used"]+b["reserved"]+t["units"]>b["capacity"]:
                self.transition(tid,"waiting_quota","queued"); return None
            f=self.fence()
            self.c.execute("UPDATE budgets SET reserved=reserved+? WHERE model=?",(t["units"],t["model"]))
            self.c.execute("UPDATE tasks SET status='claimed',actor=?,fence=?,lease_until=?,reservation='held' WHERE id=?",
                          (actor,f,min(self.clock()+ttl,t["deadline"]),tid))
            self.c.execute("UPDATE outbox SET state='claimed',fence=? WHERE task_id=?",(f,tid))
            return f
    def begin_send(self,tid,fence):
        # Commit sending marker FIRST. Any crash after it is treated as uncertain.
        with transaction(self.c):
            self.recover_locked()
            t=self.row(tid)
            if t["status"]!="claimed" or t["fence"]!=fence: return None
            if not self.permission_ok(t): self.stop_locked(t,"rejected"); return None
            self.transition(tid,"sending","sending")
            return {"task_id":tid,"idem":t["idem"],"fence":fence,
                    "grant_id":t["grant_id"],"model":t["model"],"payload_hash":t["payload_hash"]}
    def finish_send(self,tid,fence,receipt):
        kind=receipt["status"]
        if kind not in ("accepted","429","unknown","not_sent"): raise LabError("bad_receipt")
        with transaction(self.c):
            self.recover_locked()
            t=self.row(tid)
            if t["status"]!="sending" or t["fence"]!=fence or not self.permission_ok(t):
                self.evidence(tid,fence,"transport-receipt","stale_receipt",receipt)
                return False
            if kind=="accepted" and (receipt.get("idem")!=t["idem"] or receipt.get("fence")!=t["fence"]
                or receipt.get("payload_hash")!=t["payload_hash"] or not receipt.get("handle")):
                self.evidence(tid,fence,"transport-receipt","receipt_binding_mismatch",receipt)
                kind="unknown"
            if kind=="accepted":
                self.settle(t,True)
                self.transition(tid,"waiting_result","accepted")
                self.c.execute("UPDATE outbox SET provider_handle=? WHERE task_id=?",(receipt["handle"],tid))
            elif kind=="429":
                after=max(1,int(receipt["retry_after"]))
                self.settle(t,False)
                self.c.execute("UPDATE budgets SET cool_until=max(cool_until,?) WHERE model=?",(self.clock()+after,t["model"]))
                self.transition(tid,"waiting_quota","queued")
            elif kind=="unknown":
                self.settle(t,True)
                self.transition(tid,"unknown","unknown")
            else:
                self.settle(t,False)
                self.transition(tid,"failed","final")
            self.c.execute("UPDATE tasks SET lease_until=NULL WHERE id=?",(tid,))
            return True
    def dispatch(self,tid,fence,stub,mode):
        e=self.begin_send(tid,fence)
        if not e: return False
        # No transaction spans an external provider. Revocation after sending may not undo it.
        try:
            stub.register_attempt(e)
            receipt=stub.send(e,mode)
        except Exception:
            receipt={"status":"unknown"}
        return self.finish_send(tid,fence,receipt)
    def ingest(self,mid,tid,fence,data,auto=False):
        ident(mid)
        fp=digest([tid,fence,data,bool(auto)])
        with transaction(self.c):
            prev=self.c.execute("SELECT fingerprint,disposition FROM inbox WHERE message_id=?",(mid,)).fetchone()
            if prev:
                if prev["fingerprint"]!=fp: raise LabError("message_id_conflict")
                return prev["disposition"]
            self.recover_locked()
            if auto:
                disposition="auto_ignored"
            else:
                t=self.row(tid)
                if t["status"]=="waiting_result" and t["fence"]==fence and self.permission_ok(t):
                    self.c.execute("UPDATE tasks SET result_hash=? WHERE id=?",(digest(data),tid))
                    self.transition(tid,"pending_review" if t["needs_review"] else "completed","final")
                    disposition="applied"
                else:
                    self.evidence(tid,fence,mid,"late_or_unconfirmed_result",data)
                    disposition="evidence_only"
            self.c.execute("INSERT INTO inbox VALUES(?,?,?)",(mid,fp,disposition))
            return disposition
    def review(self,tid,actor,gid,verdict,payload_hash=None,result_hash=None):
        if verdict not in ("approved","changes_requested","blocked"): raise LabError("bad_verdict")
        with transaction(self.c):
            self.recover_locked()
            t=self.row(tid)
            if t["status"]!="pending_review": raise LabError("review_wrong_state")
            if t["actor"]==actor: raise LabError("independent_review_required")
            if not self.valid(gid,"review",actor): raise LabError("review_permission_denied")
            if payload_hash!=t["payload_hash"] or result_hash!=t["result_hash"]:
                raise LabError("review_hash_mismatch")
            self.c.execute("INSERT INTO reviews VALUES(?,?,?,?,?)",(tid,actor,verdict,payload_hash,result_hash))
            self.c.execute("UPDATE tasks SET reviewer=? WHERE id=?",(actor,tid))
            self.transition(tid, {"approved":"completed","changes_requested":"changes_requested","blocked":"failed"}[verdict],"final")
    def evidence_count(self): return self.c.execute("SELECT count(*) FROM evidence").fetchone()[0]

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("command",choices=("test","version"))
    a=p.parse_args()
    if a.command=="version": print("SQLite",sqlite3.sqlite_version,"journal=DELETE, synchronous=FULL, simulated local transports"); return 0
    from tests import run
    return run()

if __name__=="__main__": sys.exit(main())
