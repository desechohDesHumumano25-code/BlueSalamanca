"""Regresiones sintéticas. No hardware, red, GUI ni dependencias externas."""
from __future__ import annotations

import os
import sys
import threading
import unittest

from voz_segura import NoResourceAcquired, State, Stop, VoiceController


def require(event: threading.Event, label="barrera"):
    if not event.wait(4):
        raise AssertionError("timeout " + label)


class Gate:
    def __init__(self, blocked=False):
        self.entered = threading.Event()
        self.release = threading.Event()
        if not blocked:
            self.release.set()

    def cross(self):
        self.entered.set()
        require(self.release, "gate release")


class FixtureBackend:
    def __init__(self, trace, **faults):
        self.trace = trace
        self.faults = faults
        self.gates = {name: Gate(name in faults.get("block", ()))
                      for name in ("open", "start", "read", "close")}
        self.opened = False
        self.running = False
        self.verified = True
        self.reads = 0
        self.closes = 0
        self.aborts = 0
        self.second_read = threading.Event()
        self.stop_ref = None

    def open(self, stop):
        self.stop_ref = stop
        self.trace.append("open")
        self.opened = True       # resource acquired before possible failure
        self.verified = False
        self.gates["open"].cross()
        if self.faults.get("open_fail"):
            raise RuntimeError("synthetic open error")

    def start(self, stop):
        self.trace.append("start")
        self.running = True      # partial start may acquire before throwing
        self.gates["start"].cross()
        if self.faults.get("start_fail"):
            raise RuntimeError("synthetic start error")

    def read(self, stop, timeout):
        self.reads += 1
        if self.reads == 1:
            self.trace.append("read1")
            self.gates["read"].cross()
            if self.faults.get("read_fail"):
                raise RuntimeError("synthetic read error")
            return bytearray(b"synthetic")
        self.second_read.set()
        stop.wait(timeout)
        return None

    def abort(self):
        self.trace.append("abort")
        self.aborts += 1
        if self.faults.get("abort_fail"):
            raise RuntimeError("synthetic abort error")
        self.running = False

    def close(self):
        self.closes += 1
        self.trace.append("close_enter")
        self.gates["close"].cross()
        if self.faults.get("close_fail"):
            raise RuntimeError("synthetic close error")
        if self.faults.get("close_false"):
            return False
        if self.faults.get("false_verification"):
            return True
        self.opened = False
        self.running = False
        self.verified = True
        self.trace.append("close_confirmed")
        return True

    def closed(self):
        self.trace.append("verify_closed")
        if self.faults.get("verify_fail"):
            raise RuntimeError("synthetic proof unavailable")
        return self.verified and not self.opened and not self.running


class FixtureDecoder:
    def __init__(self, backend, trace, **faults):
        self.backend = backend
        self.trace = trace
        self.faults = faults
        self.gates = {name: Gate(name in faults.get("block", ()))
                      for name in ("decode", "finish", "decoder_close")}
        self.feeds = 0
        self.finals = 0
        self.closes = 0

    def feed(self, block):
        assert bytes(block) == b"synthetic"
        self.feeds += 1
        self.trace.append("decode")
        self.gates["decode"].cross()
        if self.faults.get("decode_fail"):
            raise RuntimeError("synthetic decode error")
        return "partial-synthetic"

    def finish(self):
        assert self.backend.verified and not self.backend.opened
        self.finals += 1
        self.trace.append("finalize")
        self.gates["finish"].cross()
        if self.faults.get("finish_fail"):
            raise RuntimeError("synthetic finalize error")
        return "final-synthetic"

    def close(self):
        self.closes += 1
        self.trace.append("decoder_close")
        self.gates["decoder_close"].cross()
        if self.faults.get("decoder_close_fail"):
            raise RuntimeError("synthetic decoder close error")
        return True


class ExitGatedController(VoiceController):
    """Positive proof: a terminal receipt alone cannot unlock the UI."""
    def __init__(self, *a, **kw):
        super().__init__(*a, **kw)
        self.exit_gate = Gate(True)

    def _record_terminal(self, session, terminal):
        super()._record_terminal(session, terminal)
        self.exit_gate.cross()


class Rig:
    def __init__(self, controller_cls=VoiceController, max_seconds=60, **faults):
        self.trace = []
        self.backend = FixtureBackend(self.trace, **faults)
        self.decoder = FixtureDecoder(self.backend, self.trace, **faults)
        # Factory must create an un-opened resource owner per generation.
        self.factories = 0
        def make():
            self.factories += 1
            return self.backend
        self.controller = controller_cls(make, lambda: self.decoder, max_seconds=max_seconds)

    def unblock(self):
        for g in (*self.backend.gates.values(), *self.decoder.gates.values()):
            g.release.set()
        if hasattr(self.controller, "exit_gate"):
            self.controller.exit_gate.release.set()

    def cleanup(self):
        self.controller.request_window_close()
        self.unblock()
        state = self.controller.wait_worker(4)
        if state.worker_alive:
            raise AssertionError("worker survived test cleanup")
        # ErrorResourceBusy purposely retains fake uncertain resource.
        # Never retry a real or fake close to hide that outcome.


class PartialInvalidOwner:
    """Has a plausible close, but not a complete owner contract."""
    def __init__(self):
        self.closes = 0

    def close(self):
        self.closes += 1
        return True

    def closed(self):
        return True


class FactoryRig(Rig):
    def __init__(self, backend_result="owner", decoder_result="owner",
                 block_factory=(), controller_cls=VoiceController, max_seconds=60, **faults):
        super().__init__(max_seconds=max_seconds, **faults)
        self.backend_result = backend_result
        self.decoder_result = decoder_result
        self.invalid_backend = PartialInvalidOwner()
        self.invalid_decoder = PartialInvalidOwner()
        self.decoder_factories = 0
        self.factory_gates = {name: Gate(name in block_factory)
                              for name in ("backend_factory", "decoder_factory")}
        def make_backend():
            self.factories += 1
            self.factory_gates["backend_factory"].cross()
            return self.factory_result(self.backend_result, self.backend, self.invalid_backend)
        def make_decoder():
            self.decoder_factories += 1
            self.factory_gates["decoder_factory"].cross()
            return self.factory_result(self.decoder_result, self.decoder, self.invalid_decoder)
        self.controller = controller_cls(make_backend, make_decoder, max_seconds=max_seconds)

    @staticmethod
    def factory_result(result, owner, invalid):
        if result == "known_empty":
            raise NoResourceAcquired("synthetic audited clean failure")
        if result == "unknown":
            raise RuntimeError("synthetic unknown acquisition")
        if result == "none":
            return None
        if result == "invalid":
            return invalid
        assert result == "owner"
        return owner

    def unblock(self):
        for gate in self.factory_gates.values():
            gate.release.set()
        if hasattr(self.controller, "timer_exit_gate"):
            self.controller.timer_exit_gate.release.set()
        super().unblock()


class TimeoutExitGatedController(ExitGatedController):
    def __init__(self, *a, **kw):
        super().__init__(*a, **kw)
        self.timer_exit_gate = Gate(True)
        self.fault_seen = threading.Event()

    def _on_timeout(self, generation):
        super()._on_timeout(generation)
        self.timer_exit_gate.cross()

    def _mark_fault(self, session, stage):
        super()._mark_fault(session, stage)
        self.fault_seen.set()


class SessionTests(unittest.TestCase):
    def rig(self, **kw):
        r = Rig(**kw)
        self.addCleanup(r.cleanup)
        return r

    def assert_stopping(self, r):
        s = r.controller.snapshot()
        self.assertEqual(s.state, State.STOPPING)
        self.assertTrue(s.worker_alive)
        self.assertFalse(s.resources_closed)
        self.assertFalse(s.can_start)
        self.assertFalse(s.can_destroy)
        self.assertIsNone(r.controller.start())
        self.assertEqual(r.factories, 1)

    def assert_idle(self, r, reason, caption="", final=False):
        s = r.controller.wait_worker(4)
        self.assertEqual(s.state, State.IDLE)
        self.assertEqual(s.reason, reason)
        self.assertTrue(s.resources_closed)
        self.assertFalse(s.worker_alive)
        self.assertTrue(s.can_start)
        self.assertEqual(s.caption, caption)
        self.assertEqual(s.final_caption, final)
        return s

    def assert_busy(self, r):
        s = r.controller.wait_worker(4)
        self.assertEqual(s.state, State.ERROR_BUSY)
        self.assertFalse(s.resources_closed)
        self.assertFalse(s.worker_alive)
        self.assertFalse(s.can_start)
        self.assertEqual(s.caption, "")
        self.assertIsNone(r.controller.start())
        self.assertEqual(r.factories, 1)
        self.assertFalse(r.controller.request_window_close().can_destroy)
        return s

    def test_01_regular_release_final_after_proof_once(self):
        r = self.rig()
        gen = r.controller.start()
        require(r.backend.second_read)
        s = r.controller.snapshot()
        self.assertEqual(s.state, State.CAPTURING)
        self.assertEqual(s.caption, "partial-synthetic")
        self.assertTrue(r.controller.stop(generation=gen))
        self.assert_idle(r, Stop.RELEASE, "final-synthetic", True)
        self.assertEqual((r.decoder.finals, r.backend.closes, r.decoder.closes), (1, 1, 1))
        self.assertLess(r.trace.index("verify_closed"), r.trace.index("finalize"))

    def test_02_release_while_open_in_flight(self):
        r = self.rig(block=("open",))
        r.controller.start()
        require(r.backend.gates["open"].entered)
        r.controller.stop()
        self.assert_stopping(r)
        r.backend.gates["open"].release.set()
        self.assert_idle(r, Stop.RELEASE)
        self.assertNotIn("start", r.trace)
        self.assertEqual((r.backend.closes, r.decoder.finals), (1, 0))

    def test_03_start_returns_after_release_never_captures(self):
        r = self.rig(block=("start",))
        gen = r.controller.start()
        require(r.backend.gates["start"].entered)
        r.controller.stop(generation=gen)
        self.assert_stopping(r)
        self.assertFalse(r.controller._publish_partial(gen, "late"))
        r.backend.gates["start"].release.set()
        self.assert_idle(r, Stop.RELEASE)
        self.assertEqual((r.backend.reads, r.backend.aborts, r.backend.closes), (0, 1, 1))

    def test_04_read_returns_after_release_frame_discarded(self):
        r = self.rig(block=("read",))
        r.controller.start()
        require(r.backend.gates["read"].entered)
        r.controller.stop()
        self.assert_stopping(r)
        r.backend.gates["read"].release.set()
        self.assert_idle(r, Stop.RELEASE)
        self.assertEqual((r.decoder.feeds, r.decoder.finals), (0, 0))

    def test_05_release_during_decode_no_partial_late_finalize_once(self):
        r = self.rig(block=("decode",))
        gen = r.controller.start()
        require(r.decoder.gates["decode"].entered)
        r.controller.stop()
        self.assert_stopping(r)
        self.assertFalse(r.controller._publish_partial(gen, "late"))
        r.decoder.gates["decode"].release.set()
        self.assert_idle(r, Stop.RELEASE, "final-synthetic", True)
        self.assertEqual(r.decoder.finals, 1)

    def test_06_cancel_during_decode_discards_final_and_caption(self):
        r = self.rig(block=("decode",))
        gen = r.controller.start()
        require(r.decoder.gates["decode"].entered)
        r.controller.stop(Stop.CANCEL)
        self.assert_stopping(r)
        self.assertFalse(r.controller._publish_partial(gen, "late"))
        r.decoder.gates["decode"].release.set()
        self.assert_idle(r, Stop.CANCEL)
        self.assertEqual(r.decoder.finals, 0)

    def test_07_focus_cancel_escalates_release_while_closing(self):
        r = self.rig(block=("close",))
        r.controller.start()
        require(r.backend.second_read)
        r.controller.stop()
        require(r.backend.gates["close"].entered)
        self.assert_stopping(r)
        self.assertTrue(r.controller.stop(Stop.FOCUS))
        # A later mouse-up cannot downgrade the cancellation.
        r.controller.stop(Stop.RELEASE)
        self.assertEqual(r.controller.snapshot().caption, "")
        r.backend.gates["close"].release.set()
        self.assert_idle(r, Stop.FOCUS)
        self.assertEqual(r.decoder.finals, 0)

    def test_08_close_blocked_no_idle_no_final_no_second_open(self):
        r = self.rig(block=("close",))
        r.controller.start()
        require(r.backend.second_read)
        r.controller.stop()
        require(r.backend.gates["close"].entered)
        self.assert_stopping(r)
        self.assertEqual(r.decoder.finals, 0)
        r.backend.gates["close"].release.set()
        self.assert_idle(r, Stop.RELEASE, "final-synthetic", True)

    def test_09_close_false_is_resource_busy(self):
        r = self.rig(close_false=True)
        r.controller.start()
        require(r.backend.second_read)
        r.controller.stop()
        s = self.assert_busy(r)
        self.assertEqual(s.error_stage, "close_unverified")

    def test_10_close_exception_is_resource_busy(self):
        r = self.rig(close_fail=True)
        r.controller.start()
        require(r.backend.second_read)
        r.controller.stop()
        self.assert_busy(r)
        self.assertEqual(r.backend.closes, 1)

    def test_11_close_success_but_proof_false_is_busy(self):
        r = self.rig(false_verification=True)
        r.controller.start()
        require(r.backend.second_read)
        r.controller.stop()
        self.assert_busy(r)

    def test_12_partial_start_failure_aborts_and_closes(self):
        r = self.rig(start_fail=True)
        r.controller.start()
        s = self.assert_idle(r, Stop.FAULT)
        self.assertEqual(s.error_stage, "start")
        self.assertEqual((r.backend.aborts, r.backend.closes), (1, 1))
        self.assertFalse(r.backend.running)

    def test_13_partial_open_failure_retains_owner_until_close(self):
        r = self.rig(open_fail=True, block=("close",))
        r.controller.start()
        require(r.backend.gates["close"].entered)
        self.assert_stopping(r)
        r.backend.gates["close"].release.set()
        s = self.assert_idle(r, Stop.FAULT)
        self.assertEqual(s.error_stage, "open")
        self.assertNotIn("start", r.trace)

    def test_14_abort_error_with_verified_close_is_safe_but_no_final(self):
        r = self.rig(abort_fail=True)
        r.controller.start()
        require(r.backend.second_read)
        r.controller.stop()
        s = self.assert_idle(r, Stop.FAULT)
        self.assertEqual(s.error_stage, "abort")
        self.assertEqual(r.decoder.finals, 0)

    def test_15_stale_callback_and_stale_mouseup_across_generations(self):
        # Fresh resource owners per start; do not reopen a previous object.
        r1, r2 = self.rig(), self.rig()
        owners = iter((r1.backend, r2.backend))
        decoders = iter((r1.decoder, r2.decoder))
        c = VoiceController(lambda: next(owners), lambda: next(decoders), max_seconds=60)
        def cleanup():
            r1.unblock()
            r2.unblock()
            c.request_window_close()
            self.assertFalse(c.wait_worker(4).worker_alive)
        self.addCleanup(cleanup)
        old = c.start()
        require(r1.backend.second_read)
        c.stop()
        self.assertEqual(c.wait_worker(4).state, State.IDLE)
        new = c.start()
        require(r2.backend.second_read)
        self.assertGreater(new, old)
        self.assertFalse(c._publish_partial(old, "old generation"))
        self.assertFalse(c.stop(Stop.RELEASE, old))
        self.assertEqual(c.snapshot().caption, "partial-synthetic")
        c.stop(Stop.CANCEL, new)
        self.assertEqual(c.wait_worker(4).state, State.IDLE)

    def test_16_terminal_receipt_not_worker_exit_no_window_destroy(self):
        r = self.rig(controller_cls=ExitGatedController)
        r.controller.start()
        require(r.backend.second_read)
        r.controller.request_window_close()
        require(r.controller.exit_gate.entered)
        self.assertTrue(r.backend.verified)
        self.assert_stopping(r)
        self.assertFalse(r.controller.request_window_close().can_destroy)
        r.controller.exit_gate.release.set()
        s = r.controller.wait_worker(4)
        self.assertEqual(s.state, State.CLOSED)
        self.assertTrue(s.can_destroy)

    def test_17_window_close_during_open_waits_for_worker(self):
        r = self.rig(block=("open",))
        r.controller.start()
        require(r.backend.gates["open"].entered)
        s = r.controller.request_window_close()
        self.assertEqual(s.state, State.STOPPING)
        self.assert_stopping(r)
        r.backend.gates["open"].release.set()
        s = r.controller.wait_worker(4)
        self.assertEqual(s.state, State.CLOSED)
        self.assertTrue(s.can_destroy)

    def test_18_idempotent_stop_and_window_close(self):
        r = self.rig(block=("close",))
        r.controller.start()
        require(r.backend.second_read)
        r.controller.stop()
        require(r.backend.gates["close"].entered)
        for _ in range(5):
            r.controller.stop()
        r.backend.gates["close"].release.set()
        self.assert_idle(r, Stop.RELEASE, "final-synthetic", True)
        self.assertFalse(r.controller.stop())
        self.assertEqual((r.backend.aborts, r.backend.closes, r.decoder.closes), (1, 1, 1))
        self.assertTrue(r.controller.request_window_close().can_destroy)
        self.assertTrue(r.controller.request_window_close().can_destroy)

    def test_19_finalize_in_flight_cancel_discards_final(self):
        r = self.rig(block=("finish",))
        r.controller.start()
        require(r.backend.second_read)
        r.controller.stop()
        require(r.decoder.gates["finish"].entered)
        self.assertTrue(r.backend.verified)
        self.assert_stopping(r)
        r.controller.stop(Stop.CANCEL)
        r.decoder.gates["finish"].release.set()
        self.assert_idle(r, Stop.CANCEL)
        self.assertEqual(r.decoder.finals, 1)

    def test_20_decoder_close_failure_does_not_unlock(self):
        r = self.rig(decoder_close_fail=True)
        r.controller.start()
        require(r.backend.second_read)
        r.controller.stop()
        self.assert_busy(r)
        self.assertTrue(r.backend.verified)

    def test_21_independent_watchdog_during_blocking_start(self):
        # Real timer, event synchronization; no exact latency claim.
        r = self.rig(block=("start",), max_seconds=1.5)
        r.controller.start()
        require(r.backend.gates["start"].entered)
        require(r.backend.stop_ref, "watchdog")
        self.assert_stopping(r)
        self.assertEqual(r.controller.snapshot().reason, Stop.TIMEOUT)
        r.backend.gates["start"].release.set()
        self.assert_idle(r, Stop.TIMEOUT)

    def test_22_read_error_cleanup(self):
        r = self.rig(read_fail=True)
        r.controller.start()
        s = self.assert_idle(r, Stop.FAULT)
        self.assertEqual(s.error_stage, "read")

    def test_23_decode_error_cleanup(self):
        r = self.rig(decode_fail=True)
        r.controller.start()
        s = self.assert_idle(r, Stop.FAULT)
        self.assertEqual(s.error_stage, "decode")

    def test_24_finalize_error_cleanup(self):
        r = self.rig(finish_fail=True)
        r.controller.start()
        require(r.backend.second_read)
        r.controller.stop()
        s = self.assert_idle(r, Stop.FAULT)
        self.assertEqual(s.error_stage, "finalize")

    def test_25_verification_raises_retains_uncertain_owner(self):
        r = self.rig(verify_fail=True)
        r.controller.start()
        require(r.backend.second_read)
        r.controller.stop()
        self.assert_busy(r)

    def test_26_key_repeat_rejected_while_open(self):
        r = self.rig(block=("open",))
        gen = r.controller.start()
        require(r.backend.gates["open"].entered)
        self.assertEqual(r.controller.snapshot().generation, gen)
        self.assertIsNone(r.controller.start())
        self.assertEqual(r.factories, 1)
        r.controller.stop(Stop.CANCEL)
        r.backend.gates["open"].release.set()
        self.assert_idle(r, Stop.CANCEL)

    def test_27_old_watchdog_cannot_cancel_new_session(self):
        r = self.rig()
        gen = r.controller.start()
        require(r.backend.second_read)
        r.controller._on_timeout(gen - 1)
        self.assertEqual(r.controller.snapshot().state, State.CAPTURING)
        r.controller.stop(Stop.CANCEL)
        self.assert_idle(r, Stop.CANCEL)

    def test_28_cancel_after_worker_exit_before_ui_commit(self):
        r = self.rig()
        gen = r.controller.start()
        require(r.backend.second_read)
        r.controller.stop(Stop.RELEASE, gen)
        # Wait directly on the fixture worker: no snapshot/reap yet.
        worker = r.controller._session.worker
        worker.join(4)
        self.assertFalse(worker.is_alive())
        self.assertTrue(r.controller.stop(Stop.CANCEL, gen))
        self.assert_idle(r, Stop.CANCEL)
        self.assertEqual(r.decoder.finals, 1)

    def test_29_close_after_worker_exit_before_ui_commit(self):
        r = self.rig()
        gen = r.controller.start()
        require(r.backend.second_read)
        r.controller.stop(Stop.RELEASE, gen)
        worker = r.controller._session.worker
        worker.join(4)
        self.assertFalse(worker.is_alive())
        s = r.controller.request_window_close()
        self.assertEqual(s.state, State.CLOSED)
        self.assertTrue(s.can_destroy)
        self.assertEqual(s.caption, "")
        self.assertFalse(s.final_caption)


    def factory_rig(self, **kw):
        r = FactoryRig(**kw)
        self.addCleanup(r.cleanup)
        return r

    def test_30_known_empty_backend_factory_fault_can_restart_only_by_new_request(self):
        r = self.factory_rig(backend_result="known_empty")
        old = r.controller.start()
        s = self.assert_idle(r, Stop.FAULT)
        self.assertEqual(s.error_stage, "backend_factory")
        self.assertEqual((r.factories, r.decoder_factories, r.backend.closes), (1, 0, 0))
        self.assertEqual(r.trace, [])
        self.assertFalse(r.controller.stop(Stop.RELEASE, old))
        # No automatic retry. A later, explicit PTT may create a new owner.
        r.backend_result = "owner"
        new = r.controller.start()
        require(r.backend.second_read)
        self.assertGreater(new, old)
        self.assertFalse(r.controller.stop(Stop.CANCEL, old))
        self.assertFalse(r.controller._publish_partial(old, "obsolete"))
        r.controller.stop(Stop.CANCEL, new)
        self.assert_idle(r, Stop.CANCEL)
        self.assertEqual((r.factories, r.decoder_factories, r.backend.closes), (2, 1, 1))

    def test_31_known_empty_decoder_factory_closes_prior_backend(self):
        r = self.factory_rig(decoder_result="known_empty", block=("close",))
        r.controller.start()
        require(r.backend.gates["close"].entered)
        self.assert_stopping(r)
        self.assertTrue(r.backend.opened)
        r.backend.gates["close"].release.set()
        s = self.assert_idle(r, Stop.FAULT)
        self.assertEqual(s.error_stage, "decoder_factory")
        self.assertEqual(r.trace, ["open", "close_enter", "close_confirmed", "verify_closed"])
        self.assertEqual((r.decoder_factories, r.decoder.closes, r.decoder.finals), (1, 0, 0))

    def test_32_generic_backend_factory_exception_is_unknown(self):
        r = self.factory_rig(backend_result="unknown")
        r.controller.start()
        s = self.assert_busy(r)
        self.assertEqual(s.error_stage, "backend_factory")
        self.assertEqual((r.decoder_factories, r.backend.closes), (0, 0))

    def test_33_generic_decoder_factory_exception_stays_busy_even_if_audio_closed(self):
        r = self.factory_rig(decoder_result="unknown")
        r.controller.start()
        s = self.assert_busy(r)
        self.assertEqual(s.error_stage, "decoder_factory")
        self.assertTrue(r.backend.verified)
        self.assertEqual((r.backend.closes, r.decoder.closes, r.decoder.finals), (1, 0, 0))

    def test_34_known_empty_decoder_does_not_discharge_failed_backend_close(self):
        r = self.factory_rig(decoder_result="known_empty", close_false=True)
        r.controller.start()
        self.assert_busy(r)
        self.assertEqual((r.backend.closes, r.decoder.closes), (1, 0))
        self.assertTrue(r.backend.opened)
        self.assertIs(r.controller._session.backend, r.backend)

    def test_35_cancel_during_known_empty_backend_factory(self):
        r = self.factory_rig(backend_result="known_empty", block_factory=("backend_factory",))
        gen = r.controller.start()
        require(r.factory_gates["backend_factory"].entered)
        r.controller.stop(Stop.CANCEL, gen)
        self.assert_stopping(r)
        self.assertFalse(r.controller._publish_partial(gen, "late"))
        r.factory_gates["backend_factory"].release.set()
        s = self.assert_idle(r, Stop.CANCEL)
        self.assertEqual(s.error_stage, "backend_factory")
        self.assertEqual(r.trace, [])

    def test_36_window_close_during_known_empty_decoder_factory(self):
        r = self.factory_rig(decoder_result="known_empty",
                             block_factory=("decoder_factory",), block=("close",))
        r.controller.start()
        require(r.factory_gates["decoder_factory"].entered)
        self.assertTrue(r.backend.opened)
        self.assertFalse(r.controller.request_window_close().can_destroy)
        self.assert_stopping(r)
        r.factory_gates["decoder_factory"].release.set()
        require(r.backend.gates["close"].entered)
        self.assert_stopping(r)
        r.backend.gates["close"].release.set()
        s = r.controller.wait_worker(4)
        self.assertEqual(s.state, State.CLOSED)
        self.assertTrue(s.can_destroy)
        self.assertTrue(s.resources_closed)
        self.assertEqual(s.error_stage, "decoder_factory")
        self.assertEqual((r.backend.closes, r.decoder.finals), (1, 0))

    def test_37_none_backend_factory_is_fault_and_uncertain(self):
        r = self.factory_rig(backend_result="none")
        r.controller.start()
        s = self.assert_busy(r)
        self.assertEqual(s.error_stage, "backend_factory")
        self.assertEqual(r.trace, [])

    def test_38_malformed_backend_owner_not_treated_as_closed(self):
        r = self.factory_rig(backend_result="invalid")
        r.controller.start()
        s = self.assert_busy(r)
        self.assertEqual(s.error_stage, "backend_factory")
        self.assertIs(r.controller._session.backend, r.invalid_backend)
        self.assertEqual(r.invalid_backend.closes, 0)

    def test_39_none_decoder_factory_is_fault_and_uncertain(self):
        r = self.factory_rig(decoder_result="none")
        r.controller.start()
        s = self.assert_busy(r)
        self.assertEqual(s.error_stage, "decoder_factory")
        self.assertTrue(r.backend.verified)
        self.assertEqual(r.backend.closes, 1)

    def test_40_malformed_decoder_owner_not_treated_as_closed(self):
        r = self.factory_rig(decoder_result="invalid")
        r.controller.start()
        s = self.assert_busy(r)
        self.assertEqual(s.error_stage, "decoder_factory")
        self.assertIs(r.controller._session.decoder, r.invalid_decoder)
        self.assertEqual(r.invalid_decoder.closes, 0)
        self.assertTrue(r.backend.verified)

    def test_41_typed_exception_outside_factory_cannot_discharge_uncertainty(self):
        r = self.factory_rig(close_false=True)
        def bad_open(stop):
            r.backend.opened = True
            r.backend.verified = False
            raise NoResourceAcquired("not a factory receipt")
        r.backend.open = bad_open
        r.controller.start()
        s = self.assert_busy(r)
        self.assertEqual(s.error_stage, "open")
        self.assertTrue(r.backend.opened)
        self.assertEqual(r.backend.closes, 1)

    def test_42_timeout_after_partial_discards_text_and_does_not_finalize(self):
        r = self.rig(block=("close",))
        gen = r.controller.start()
        require(r.backend.second_read)
        self.assertEqual(r.controller.snapshot().caption, "partial-synthetic")
        # Invoke watchdog event at the deterministic partial-text barrier.
        r.controller._on_timeout(gen)
        require(r.backend.gates["close"].entered)
        self.assert_stopping(r)
        self.assertEqual(r.controller.snapshot().caption, "")
        self.assertFalse(r.controller._publish_partial(gen, "late"))
        r.controller.stop(Stop.RELEASE, gen)
        r.backend.gates["close"].release.set()
        self.assert_idle(r, Stop.TIMEOUT)
        self.assertEqual(r.decoder.finals, 0)

    def test_43_known_empty_receipt_waits_for_timer_and_actual_worker_exit(self):
        r = self.factory_rig(backend_result="known_empty", block_factory=("backend_factory",),
                             controller_cls=TimeoutExitGatedController, max_seconds=0.5)
        r.controller.start()
        require(r.factory_gates["backend_factory"].entered)
        require(r.controller.timer_exit_gate.entered, "timer callback")
        session = r.controller._session
        self.assertTrue(session.watchdog.is_alive())
        r.factory_gates["backend_factory"].release.set()
        require(r.controller.fault_seen)
        self.assert_stopping(r)
        self.assertIsNone(session.terminal)
        self.assertTrue(session.watchdog.is_alive())
        r.controller.timer_exit_gate.release.set()
        require(r.controller.exit_gate.entered)
        self.assertTrue(session.terminal.resources_closed)
        self.assertFalse(session.watchdog.is_alive())
        self.assert_stopping(r)
        r.controller.exit_gate.release.set()
        s = self.assert_idle(r, Stop.TIMEOUT)
        self.assertEqual(s.error_stage, "backend_factory")
        self.assertFalse(session.worker.is_alive())

    def test_44_unknown_factory_failure_after_cancel_does_not_unlock(self):
        r = self.factory_rig(decoder_result="unknown", block_factory=("decoder_factory",))
        r.controller.start()
        require(r.factory_gates["decoder_factory"].entered)
        r.controller.stop(Stop.CANCEL)
        self.assert_stopping(r)
        r.factory_gates["decoder_factory"].release.set()
        s = self.assert_busy(r)
        self.assertEqual(s.reason, Stop.CANCEL)
        self.assertEqual(s.error_stage, "decoder_factory")
        self.assertTrue(r.backend.verified)

    def test_45_cancel_during_factory_returning_valid_backend_closes_owner(self):
        r = self.factory_rig(block_factory=("backend_factory",))
        r.controller.start()
        require(r.factory_gates["backend_factory"].entered)
        r.controller.stop(Stop.CANCEL)
        self.assert_stopping(r)
        r.factory_gates["backend_factory"].release.set()
        self.assert_idle(r, Stop.CANCEL)
        self.assertEqual(r.trace, ["close_enter", "close_confirmed", "verify_closed"])
        self.assertEqual((r.decoder_factories, r.backend.aborts, r.backend.closes), (0, 0, 1))

    def test_46_cancel_during_factory_returning_valid_decoder_closes_both_owners(self):
        r = self.factory_rig(block_factory=("decoder_factory",))
        r.controller.start()
        require(r.factory_gates["decoder_factory"].entered)
        r.controller.stop(Stop.CANCEL)
        self.assert_stopping(r)
        r.factory_gates["decoder_factory"].release.set()
        self.assert_idle(r, Stop.CANCEL)
        self.assertEqual(r.trace, ["open", "close_enter", "close_confirmed",
                                   "verify_closed", "decoder_close"])
        self.assertEqual((r.decoder.closes, r.decoder.finals), (1, 0))


def synthetic_only_audit(event, args):
    if event == "open":
        _, mode, flags = args
        if ((isinstance(mode, str) and any(c in mode for c in "wax+"))
                or (isinstance(flags, int)
                    and flags & (os.O_WRONLY | os.O_RDWR | os.O_CREAT | os.O_TRUNC | os.O_APPEND))):
            raise PermissionError("regresion: escritura a disco denegada")
    if (event.startswith("socket.") or event in ("subprocess.Popen", "os.system")
            or event.startswith("ctypes.")):
        raise PermissionError("regresion: I/O externo denegado")
    if event == "import" and args[0].split(".")[0] in ("sounddevice", "sherpa_onnx", "numpy", "tkinter"):
        raise PermissionError("regresion: hardware/modelo/GUI denegado")


def main():
    # Guard applies only in this short-lived test process, not the OS.
    sys.addaudithook(synthetic_only_audit)
    suite = unittest.defaultTestLoader.loadTestsFromTestCase(SessionTests)
    result = unittest.TextTestRunner(verbosity=2).run(suite)
    # Independent no-leftover check after all fixture cleanups.
    leftovers = [t.name for t in threading.enumerate()
                 if t.name == "SalamancaVoiceWorker" or isinstance(t, threading.Timer)]
    print("Synthetic-only: tests=%d failures=%d errors=%d live_workers_or_timers=%d"
          % (result.testsRun, len(result.failures), len(result.errors), len(leftovers)))
    return 0 if result.wasSuccessful() and not leftovers else 1


if __name__ == "__main__":
    raise SystemExit(main())
