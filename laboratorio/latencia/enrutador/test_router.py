import concurrent.futures
import threading
import unittest
from router import *

class FakeClock:
    t = 10 * NS
    def __call__(self): return self.t
    def advance(self, delta): self.t += delta

TARGET = Target("synthetic-app-1", "window-1", "focus-1")
OTHER = Target("synthetic-app-2", "window-2", "focus-2")
ELS = (Element("save1", "Guardar", "button"), Element("cancel", "Cancelar", "button"))

def start(clock=None, elements=ELS):
    clock = clock or FakeClock()
    r = Router(TARGET, clock)
    assert r.grant("lease1", TARGET, 2 * NS)
    assert r.publish(TARGET, r.generation, clock(), tuple(elements))
    return r, clock

class Tests(unittest.TestCase):
    def test_exact_and_inert(self):
        r, _ = start()
        result = r.route("req1", "lease1", TARGET, 'clic en "Guardar"')
        self.assertEqual(result.outcome, "proposal_only")
        self.assertEqual(result.proposal.element_id, "save1")
        self.assertFalse(result.proposal.executable)
        self.assertEqual(len(result.proposal.snapshot_digest), 64)

    def test_false_positive_grammar(self):
        r, _ = start()
        inputs = ['no hagas clic en "Guardar"', 'no clic en "Guardar"', 'clic en Guardar',
          'clic en "guardar"', 'clic en "Guardar "',
          'clic en "Guardar" y pulsa "Cancelar"', 'clic en "Guar"',
          '¿puedes hacer clic en "Guardar"?', 'clic en "Guardar"\n',
          'clic en "Guardar"\u0000', 'click "Guardar"\nclick "Cancelar"',
          'clic en "Guardar" o no', 'ejecuta "Guardar"', 'clic en ""',
          'clic en "Guardar" $()', 'clic en "Cancelar" solo si quieres',
          'clic en "Guardаr"'] # last contains Cyrillic a; no fuzzy/confusable match
        for i, text in enumerate(inputs):
            with self.subTest(text=text):
                self.assertEqual(r.route(f"f{i}", "lease1", TARGET, text).outcome,
                                 "fallback_no_action")

    def test_duplicate_hidden_label(self):
        r, _ = start(elements=ELS + (Element("save2", "Guardar", "button", visible=False),))
        self.assertIsNone(r.route("r", "lease1", TARGET, 'clic en "Guardar"').proposal)

    def test_wrong_role_and_disabled(self):
        r, _ = start(elements=(Element("s", "Guardar", "text"),
                               Element("c", "Cancelar", "button", enabled=False)))
        for i, label in enumerate(("Guardar", "Cancelar")):
            self.assertIsNone(r.route(f"r{i}", "lease1", TARGET, f'click "{label}"').proposal)

    def test_no_lease_wrong_target_wrong_token(self):
        c = FakeClock(); r = Router(TARGET, c)
        self.assertIsNone(r.route("no", "lease1", TARGET, 'click "Guardar"').proposal)
        r, _ = start(c)
        self.assertIsNone(r.route("other", "lease1", OTHER, 'click "Guardar"').proposal)
        self.assertIsNone(r.route("bad", "lease2", TARGET, 'click "Guardar"').proposal)

    def test_snapshot_expires_even_if_lease_valid(self):
        r, c = start()
        c.advance(MAX_SNAPSHOT_NS + 1)
        self.assertEqual(r.route("r", "lease1", TARGET, 'click "Guardar"').reason,
                         "observation_expired")
        self.assertIsNone(r.observation)
        self.assertIsNone(r.index)

    def test_lease_expires_even_if_snapshot_fresh(self):
        r, c = start()
        c.advance(NS + NS // 2)
        self.assertTrue(r.publish(TARGET, r.generation, c(), ELS))
        c.advance(NS // 2)
        self.assertEqual(r.route("r", "lease1", TARGET, 'click "Guardar"').reason,
                         "authorization_denied")
        self.assertIsNone(r.lease)
        self.assertTrue(r.stopped)
        self.assertIsNone(r.observation)

    def test_events_and_stale_generation(self):
        for event in ("value", "tree"):
            r, c = start()
            self.assertIsNotNone(r.route("a", "lease1", TARGET, 'click "Guardar"').proposal)
            old = r.generation
            r.event(event)
            self.assertFalse(r.publish(TARGET, old, c(), ELS))
            self.assertIsNone(r.route("r", "lease1", TARGET, 'click "Guardar"').proposal)
            self.assertTrue(r.publish(TARGET, r.generation, c(), ELS))
            self.assertIsNotNone(r.route("fresh", "lease1", TARGET, 'click "Guardar"').proposal)

    def test_stop_revocation_focus_app_unknown(self):
        for event in ("STOP", "revocation", "focus", "app", "unknown"):
            r, c = start()
            r.event(event)
            self.assertFalse(r.publish(TARGET, r.generation, c(), ELS))
            self.assertIsNone(r.route("r", "lease1", TARGET, 'click "Guardar"').proposal)
            self.assertFalse(r.grant("lease1", TARGET, NS))
            self.assertTrue(r.grant("new", TARGET, NS))
            self.assertTrue(r.publish(TARGET, r.generation, c(), ELS))
            self.assertIsNone(r.route("bad", "lease1", TARGET, 'click "Guardar"').proposal)
            self.assertIsNotNone(r.route("new", "new", TARGET, 'click "Guardar"').proposal)

    def test_focus_target_switch(self):
        r, c = start()
        r.event("focus", OTHER)
        self.assertFalse(r.publish(TARGET, r.generation, c(), ELS))
        self.assertFalse(r.grant("new", TARGET, NS))
        self.assertTrue(r.grant("new", OTHER, NS))
        self.assertTrue(r.publish(OTHER, r.generation, c(), ELS))
        self.assertIsNone(r.route("r", "new", TARGET, 'click "Guardar"').proposal)
        self.assertEqual(r.route("r2", "new", OTHER, 'click "Guardar"').proposal.target, OTHER)

    def test_cache_exact_hash_and_immutable_observation(self):
        r, c = start()
        a = r.route("r1", "lease1", TARGET, 'click "Guardar"').proposal
        self.assertEqual(r.index_builds, 1)
        b = r.route("r2", "lease1", TARGET, 'click "Guardar"').proposal
        self.assertEqual(a.snapshot_digest, b.snapshot_digest)
        self.assertEqual(r.index_builds, 1)
        self.assertTrue(r.publish(TARGET, r.generation, c(), (Element("other", "Guardar", "button"),)))
        cprop = r.route("r3", "lease1", TARGET, 'click "Guardar"').proposal
        self.assertNotEqual(a.snapshot_digest, cprop.snapshot_digest)
        self.assertEqual(cprop.element_id, "other")
        self.assertEqual(r.index_builds, 2)

    def test_stale_capture_timestamp(self):
        r, c = start()
        self.assertFalse(r.publish(TARGET, r.generation, c() - 1, ELS))
        self.assertFalse(r.publish(TARGET, r.generation, c() + 1, ELS))
        self.assertFalse(r.publish(TARGET, r.generation, c() - MAX_SNAPSHOT_NS - 1, ELS))

    def test_invalid_snapshot(self):
        r, c = start()
        self.assertIsNotNone(r.route("r0","lease1",TARGET,'click "Guardar"').proposal)
        self.assertFalse(r.publish(TARGET, r.generation, c(), ELS + ELS))
        self.assertIsNone(r.route("r1","lease1",TARGET,'click "Guardar"').proposal)
        self.assertIsNone(r.index)
        self.assertFalse(r.publish(TARGET, r.generation, c(), (Element("", "Guardar", "button"),)))

    def test_forced_race_stop_value_focus_expiry_and_republish(self):
        for change in ("STOP", "value", "focus", "expiry", "republish"):
            r, c = start()
            def event():
                if change == "expiry": c.advance(2 * NS)
                elif change == "republish":
                    r.publish(TARGET, r.generation, c(), (Element("later","Guardar","button"),))
                else: r.event(change)
            result = r.route("race", "lease1", TARGET, 'click "Guardar"',
                             _test_between_lookup_and_commit=event)
            self.assertIsNone(result.proposal, change)

    def test_concurrent_stop_before_proposal(self):
        r, _ = start()
        lookup = threading.Event()
        revoked = threading.Event()
        def hook():
            lookup.set()
            assert revoked.wait(2)
        def stop_worker():
            assert lookup.wait(2)
            r.event("STOP")
            revoked.set()
        worker = threading.Thread(target=stop_worker)
        worker.start()
        out = r.route("q", "lease1", TARGET, 'click "Guardar"',
                      _test_between_lookup_and_commit=hook)
        worker.join(2)
        self.assertFalse(worker.is_alive())
        self.assertIsNone(out.proposal)

    def test_concurrent_dedup(self):
        r, _ = start()
        bar = threading.Barrier(16)
        def call(_):
            bar.wait()
            return r.route("same", "lease1", TARGET, 'click "Guardar"')
        with concurrent.futures.ThreadPoolExecutor(max_workers=16) as ex:
            out = list(ex.map(call, range(16)))
        self.assertEqual(sum(x.proposal is not None for x in out), 1)
        self.assertEqual(sum(x.reason == "duplicate_request" for x in out), 15)

    def test_duplicate_across_fallback_and_new_lease(self):
        r, c = start()
        self.assertIsNone(r.route("x", "lease1", TARGET, 'no').proposal)
        r.event("STOP")
        self.assertTrue(r.grant("new", TARGET, NS))
        self.assertTrue(r.publish(TARGET, r.generation, c(), ELS))
        self.assertEqual(r.route("x", "new", TARGET, 'click "Guardar"').reason, "duplicate_request")

if __name__ == "__main__":
    unittest.main(verbosity=2)

