"""Deterministic local tests. All artifacts remain in a unique directory under lab."""
import os, sys, unittest, tempfile, subprocess, sqlite3, json
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
from threading import Barrier
from coordinator import Coordinator, StubTransport, LabError, ROOT

RUN=None
class Clock:
    def __init__(self): self.t=1000.0
    def __call__(self): return self.t
    def advance(self,s): self.t+=s

def crash_worker(db,sdb,tid,fence,after_effect):
    c=Coordinator(db,lambda:1000.)
    e=c.begin_send(tid,int(fence))
    if not e: os._exit(91)
    if after_effect in ("effect","receipt"):
        s=StubTransport(sdb)
        s.register_attempt(e)
        receipt=s.send(e,"crash_before_receipt" if after_effect=="effect" else "accepted")
        if receipt["status"]!="accepted": os._exit(92)
    # Real abrupt process exit: no normal close or finish_send.
    os._exit(73)

class Cases(unittest.TestCase):
    def setUp(self):
        self.folder=RUN/self._testMethodName
        self.folder.mkdir()
        self.path=self.folder/"coordinator.sqlite3"
        self.stubpath=self.folder/"stub.sqlite3"
        self.clock=Clock()
        self.c=Coordinator(self.path,self.clock)
        self.s=StubTransport(self.stubpath)
        self.c.register("author","worker"); self.c.register("reviewer","reviewer")
        self.c.add_budget("modelA",100)
        self.c.grant("writeA","author","dispatch",ttl=300)
        self.c.grant("readR","reviewer","review",ttl=300)
    def tearDown(self):
        self.assertEqual(self.c.c.execute("PRAGMA integrity_check").fetchone()[0],"ok")
        self.assertEqual(self.s.conn.execute("PRAGMA integrity_check").fetchone()[0],"ok")
        self.c.close(); self.s.close()
    def task(self,idem="test",review=True,units=10,deadline=120):
        return self.c.enqueue(idem,"writeA","modelA",units,{"fixture":idem},review,deadline)
    def reopen(self):
        self.c.close()
        self.c=Coordinator(self.path,self.clock)
    def assertState(self,tid,state,out):
        self.assertEqual(self.c.row(tid)["status"],state)
        self.assertEqual(self.c.outbox(tid)["state"],out)
    def test_01_full_sync_and_rollback_journal(self):
        self.assertEqual(self.c.c.execute("PRAGMA synchronous").fetchone()[0],2)
        self.assertEqual(self.c.c.execute("PRAGMA journal_mode").fetchone()[0],"delete")
        self.assertEqual(self.c.c.execute("PRAGMA busy_timeout").fetchone()[0],5000)
    def test_02_enqueue_idempotency_conflict(self):
        t=self.task(); self.assertEqual(t,self.task())
        with self.assertRaisesRegex(LabError,"idempotency_conflict"): self.task(units=11)
        self.assertEqual(self.c.c.execute("SELECT count(*) FROM outbox").fetchone()[0],1)
    def test_03_two_concurrent_claims(self):
        t=self.task(); gate=Barrier(2)
        def attempt():
            c=Coordinator(self.path,self.clock)
            try:
                gate.wait(timeout=4)
                return c.claim(t,"author")
            finally: c.close()
        with ThreadPoolExecutor(max_workers=2) as ex:
            a,b=ex.submit(attempt),ex.submit(attempt)
            fences=[a.result(timeout=8),b.result(timeout=8)]
        self.assertEqual(sum(f is not None for f in fences),1)
        self.assertEqual(self.c.budget("modelA")["reserved"],10)
    def test_04_claim_crash_before_dispatch_reclaims(self):
        t=self.task(); f=self.c.claim(t,"author",ttl=2)
        self.reopen(); self.clock.advance(3); self.c.recover()
        self.assertState(t,"queued","queued")
        g=self.c.claim(t,"author")
        self.assertGreater(g,f)
        self.assertFalse(self.c.dispatch(t,f,self.s,"accepted"))
        self.assertEqual(self.s.count(),0)
        self.assertTrue(self.c.dispatch(t,g,self.s,"accepted"))
        self.assertEqual(self.s.effects(),1)
        self.assertState(t,"waiting_result","accepted")
    def _real_crash(self,after_effect):
        t=self.task(); f=self.c.claim(t,"author",ttl=2)
        proc=subprocess.run([sys.executable,"-B",str(Path(__file__).resolve()),"crash",str(self.path),str(self.stubpath),t,str(f),after_effect],
                            cwd=str(ROOT),capture_output=True,timeout=10)
        self.assertEqual(proc.returncode,73,proc.stderr.decode(errors="replace"))
        self.reopen()
        self.assertState(t,"sending","sending")
        self.clock.advance(3); self.c.recover()
        self.assertState(t,"unknown","unknown")
        self.assertIsNone(self.c.claim(t,"author"))
        self.assertFalse(self.c.dispatch(t,f,self.s,"accepted"))
        self.assertEqual(self.s.effects(),int(after_effect in ("effect","receipt")))
        self.assertEqual(self.c.budget("modelA")["reserved"],0)
        self.assertEqual(self.c.budget("modelA")["used"],10)
        self.assertEqual(self.c.ingest("late",t,f,{"reply":"known?"}),"evidence_only")
        self.assertIsNone(self.c.row(t)["result_hash"])
    def test_05_real_abrupt_exit_after_marker(self): self._real_crash("no")
    def test_06_real_abrupt_exit_after_provider_effect(self): self._real_crash("effect")
    def test_07_timeout_uncertain_never_retry(self):
        for ix,mode in enumerate(("unknown_effect","unknown_no_effect")):
            tid=self.task(idem=f"unknown-{ix}")
            f=self.c.claim(tid,"author")
            self.assertTrue(self.c.dispatch(tid,f,self.s,mode))
            self.assertState(tid,"unknown","unknown")
            self.reopen()
            self.assertIsNone(self.c.claim(tid,"author"))
            self.assertFalse(self.c.dispatch(tid,f,self.s,"accepted"))
        self.assertEqual(self.s.count(),2); self.assertEqual(self.s.effects(),1)
        self.assertEqual(self.c.budget("modelA")["used"],20)
    def test_08_duplicate_after_accepted(self):
        t=self.task(); f=self.c.claim(t,"author")
        self.assertTrue(self.c.dispatch(t,f,self.s,"accepted"))
        self.assertFalse(self.c.dispatch(t,f,self.s,"accepted"))
        self.assertEqual(self.s.count(),1)
        self.assertEqual(self.c.ingest("msg",t,f,{"result":"ok"}),"applied")
        self.assertEqual(self.c.ingest("msg",t,f,{"result":"ok"}),"applied")
        with self.assertRaisesRegex(LabError,"message_id_conflict"): self.c.ingest("msg",t,f,{"result":"different"})
        self.assertState(t,"pending_review","final")
        self.assertEqual(self.c.c.execute("SELECT count(*) FROM inbox").fetchone()[0],1)
    def test_09_cancel_in_flight_result_evidence(self):
        t=self.task(); f=self.c.claim(t,"author")
        self.c.dispatch(t,f,self.s,"accepted")
        self.c.cancel(t)
        self.assertEqual(self.c.ingest("late1",t,f,{"reply":"ignored"}),"evidence_only")
        self.assertEqual(self.c.ingest("late1",t,f,{"reply":"ignored"}),"evidence_only")
        self.assertEqual(self.c.evidence_count(),1)
        self.assertState(t,"cancelled","final")
        self.assertIsNone(self.c.row(t)["result_hash"])
        self.assertEqual(self.c.budget("modelA")["used"],10)
    def test_10_revoked_before_send_zero_calls(self):
        t=self.task(); f=self.c.claim(t,"author")
        self.c.revoke("writeA")
        self.assertFalse(self.c.dispatch(t,f,self.s,"accepted"))
        self.assertState(t,"rejected","final"); self.assertEqual(self.s.count(),0)
        self.assertEqual(self.c.budget("modelA")["reserved"],0)
    def test_11_expired_before_send_zero_calls(self):
        self.c.grant("short","author","dispatch",ttl=2)
        t=self.c.enqueue("short","short","modelA",10,{"fixture":1})
        f=self.c.claim(t,"author")
        self.clock.advance(2)
        self.assertFalse(self.c.dispatch(t,f,self.s,"accepted"))
        self.assertEqual(self.s.count(),0); self.assertState(t,"rejected","final")
    def test_12_quota_429_persisted_per_model(self):
        a,b=self.task("a"),self.task("b")
        f=self.c.claim(a,"author")
        self.c.dispatch(a,f,self.s,"429")
        self.assertState(a,"waiting_quota","queued")
        self.assertEqual(self.c.budget("modelA")["cool_until"],1030)
        self.assertEqual(self.c.budget("modelA")["reserved"],0)
        self.reopen(); self.clock.advance(29)
        self.assertIsNone(self.c.claim(a,"author")); self.assertIsNone(self.c.claim(b,"author"))
        self.assertEqual(self.s.count(),1)
        self.clock.advance(1)
        g=self.c.claim(a,"author")
        self.assertGreater(g,f)
        self.c.dispatch(a,g,self.s,"accepted")
        self.assertEqual(self.s.count(),2); self.assertEqual(self.s.effects(),1)
    def test_13_budget_cap_atomic(self):
        a,b=self.task("a",units=95),self.task("b",units=6)
        self.assertIsNotNone(self.c.claim(a,"author"))
        self.assertIsNone(self.c.claim(b,"author"))
        self.assertEqual(self.c.budget("modelA")["reserved"],95)
        self.c.cancel(a)
        self.assertIsNotNone(self.c.claim(b,"author"))
    def test_14_self_review_denied_independent_review(self):
        t=self.task(); f=self.c.claim(t,"author")
        self.c.dispatch(t,f,self.s,"accepted")
        self.c.ingest("reply",t,f,{"fixture":"ok"})
        with self.assertRaisesRegex(LabError,"independent_review_required"):
            self.c.review(t,"author","writeA","approved")
        with self.assertRaisesRegex(LabError,"review_permission_denied"):
            self.c.review(t,"reviewer","writeA","approved")
        self.assertState(t,"pending_review","final")
        row=self.c.row(t)
        self.c.review(t,"reviewer","readR","approved",row["payload_hash"],row["result_hash"])
        self.assertState(t,"completed","final")
        self.assertEqual(self.c.row(t)["reviewer"],"reviewer")
        with self.assertRaisesRegex(LabError,"review_wrong_state"):
            self.c.review(t,"reviewer","readR","approved")
    def test_15_autoreply_discard_and_stale_fence(self):
        t=self.task(); f=self.c.claim(t,"author")
        self.c.dispatch(t,f,self.s,"accepted")
        self.assertEqual(self.c.ingest("auto",t,f,{},auto=True),"auto_ignored")
        self.assertEqual(self.c.ingest("stale",t,f-1,{"bad":"old"}),"evidence_only")
        self.assertState(t,"waiting_result","accepted")
        self.assertEqual(self.c.ingest("fresh",t,f,{"ok":"new"}),"applied")
        self.assertState(t,"pending_review","final")
    def test_16_revoke_after_start_late_receipt(self):
        t=self.task(); f=self.c.claim(t,"author")
        e=self.c.begin_send(t,f)
        self.s.register_attempt(e)
        response=self.s.send(e,"accepted")
        self.c.revoke("writeA")
        self.assertFalse(self.c.finish_send(t,f,response))
        self.assertState(t,"rejected","unknown")
        self.assertEqual(self.c.evidence_count(),1)
        self.assertEqual(self.s.effects(),1)
        self.assertEqual(self.c.budget("modelA")["used"],10)
    def test_17_deadline_and_late_response(self):
        t=self.task(deadline=4); f=self.c.claim(t,"author")
        self.c.dispatch(t,f,self.s,"accepted")
        self.clock.advance(4)
        self.assertEqual(self.c.ingest("late",t,f,{"reply":"ignored"}),"evidence_only")
        self.assertState(t,"rejected","final")
    def test_18_confirmed_not_sent_no_retry(self):
        t=self.task(); f=self.c.claim(t,"author")
        self.c.dispatch(t,f,self.s,"not_sent")
        self.assertState(t,"failed","final")
        self.assertEqual(self.s.effects(),0)
        self.assertEqual(self.c.budget("modelA")["used"],0)
        self.assertIsNone(self.c.claim(t,"author"))
    def test_19_authorized_no_review_direct_complete(self):
        t=self.task(review=False); f=self.c.claim(t,"author")
        self.c.dispatch(t,f,self.s,"accepted")
        self.assertEqual(self.c.ingest("msg",t,f,{"fixture":"ok"}),"applied")
        self.assertState(t,"completed","final")
        self.c.cancel(t)
        self.assertState(t,"completed","final")
    def test_20_review_grant_revocation(self):
        t=self.task(); f=self.c.claim(t,"author")
        self.c.dispatch(t,f,self.s,"accepted")
        self.c.ingest("reply",t,f,{"fixture":"ok"})
        self.c.revoke("readR")
        with self.assertRaisesRegex(LabError,"review_permission_denied"):
            self.c.review(t,"reviewer","readR","approved")
        self.assertState(t,"pending_review","final")

    def test_21_destination_rejects_stale_fence_after_takeover(self):
        t=self.task(); a=self.c.claim(t,"author",ttl=2)
        row=self.c.row(t)
        envelope={"idem":row["idem"],"fence":a,"payload_hash":row["payload_hash"]}
        self.s.register_attempt(envelope)
        self.clock.advance(3); self.c.recover()
        b=self.c.claim(t,"author")
        self.assertGreater(b,a)
        new=self.c.begin_send(t,b); self.s.register_attempt(new)
        with self.assertRaisesRegex(LabError,"destination_fence_or_payload_rejected"):
            self.s.send(envelope,"accepted")
        self.assertEqual(self.s.count(),0)
        receipt=self.s.send(new,"accepted"); self.c.finish_send(t,b,receipt)
        self.assertEqual(self.s.effects(),1)
        self.assertState(t,"waiting_result","accepted")
    def test_22_receipt_bound_to_request_hash(self):
        t=self.task(); f=self.c.claim(t,"author")
        e=self.c.begin_send(t,f); self.s.register_attempt(e)
        receipt=self.s.send(e,"accepted")
        receipt["payload_hash"]="forged"
        self.c.finish_send(t,f,receipt)
        self.assertState(t,"unknown","unknown")
        self.assertEqual(self.c.evidence_count(),1)
        self.assertIsNone(self.c.claim(t,"author"))
    def test_23_review_hash_mismatch_and_immutable_payload(self):
        t=self.task(); f=self.c.claim(t,"author")
        self.c.dispatch(t,f,self.s,"accepted")
        self.c.ingest("reply",t,f,{"fixture":"ok"})
        row=self.c.row(t)
        with self.assertRaisesRegex(LabError,"review_hash_mismatch"):
            self.c.review(t,"reviewer","readR","approved","wrong",row["result_hash"])
        self.assertState(t,"pending_review","final")
        with self.assertRaisesRegex(sqlite3.IntegrityError,"immutable_task_payload"):
            self.c.c.execute("UPDATE tasks SET payload_hash='changed' WHERE id=?",(t,))
        self.c.review(t,"reviewer","readR","approved",row["payload_hash"],row["result_hash"])
        with self.assertRaisesRegex(sqlite3.IntegrityError,"immutable_result"):
            self.c.c.execute("UPDATE tasks SET result_hash='changed' WHERE id=?",(t,))
        self.assertState(t,"completed","final")
    def test_24_actual_crash_after_receipt_before_commit(self): self._real_crash("receipt")

def run():
    global RUN
    root=ROOT/"runs"
    root.mkdir(exist_ok=True)
    RUN=Path(tempfile.mkdtemp(prefix="test-",dir=root))
    print("SQLITE",sqlite3.sqlite_version,"FIXTURE_DIR",RUN,flush=True)
    suite=unittest.defaultTestLoader.loadTestsFromTestCase(Cases)
    result=unittest.TextTestRunner(verbosity=2).run(suite)
    print("RESULT",result.testsRun,"passed",result.testsRun-len(result.failures)-len(result.errors),
          "failed",len(result.failures),"errors",len(result.errors),"network_calls=0",flush=True)
    return int(not result.wasSuccessful())

if __name__=="__main__":
    if len(sys.argv)>1 and sys.argv[1]=="crash": crash_worker(*sys.argv[2:])
    sys.exit(run())
