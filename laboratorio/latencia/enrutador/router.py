"""Synthetic-only observation router. No UI/IPC/network/model/execution adapters."""
from __future__ import annotations
import hashlib
import json
import re
import threading
import time
from dataclasses import dataclass
from typing import Callable

NS = 1_000_000_000
EVENTS = frozenset(("app", "focus", "value", "tree", "STOP", "revocation"))
GRAMMAR = re.compile(r'(?:clic en|click|pulsa|presiona) "([^"\r\n\x00-\x1f]{1,128})"')
ID_RE = re.compile(r"[A-Za-z0-9_-]{1,64}")
MAX_ELEMENTS = 4096
MAX_SEEN = 100_000
MAX_LEASE_NS = 60 * NS
MAX_SNAPSHOT_NS = NS

@dataclass(frozen=True)
class Target:
    app_instance: str
    window_id: str
    focus_id: str

@dataclass(frozen=True)
class Element:
    element_id: str
    label: str
    role: str
    visible: bool = True
    enabled: bool = True

@dataclass(frozen=True)
class Snapshot:
    target: Target
    generation: int
    observed_ns: int
    digest: str
    elements: tuple[Element, ...]

@dataclass(frozen=True)
class Lease:
    token: str
    target: Target
    expires_ns: int

@dataclass(frozen=True)
class Proposal:
    request_id: str
    target: Target
    generation: int
    snapshot_digest: str
    element_id: str
    exact_label: str
    kind: str = "proposal_only"
    verb: str = "click"
    executable: bool = False

@dataclass(frozen=True)
class Result:
    outcome: str
    reason: str
    proposal: Proposal | None = None

def deny(reason):
    return Result("fallback_no_action", reason)

def snapshot_digest(target, generation, elements):
    # Canonical representation of synthetic provider fields, not a raw frame hash.
    data = [target.app_instance, target.window_id, target.focus_id, generation,
            [[e.element_id, e.label, e.role, e.visible, e.enabled] for e in elements]]
    return hashlib.sha256(json.dumps(data, ensure_ascii=False, separators=(",", ":"))
                          .encode("utf-8")).hexdigest()

class Router:
    """All mutations serialized. No authorizations or actions in observation cache."""
    def __init__(self, target: Target, now: Callable[[], int] = time.monotonic_ns):
        self.now = now
        self.lock = threading.RLock()
        self.target = target
        self.generation = 0
        self.observation: Snapshot | None = None
        self.lease: Lease | None = None
        self.stopped = True
        self.index_key = None
        self.index = None
        self.seen: set[str] = set()
        self.used_tokens: set[str] = set()
        self.index_builds = 0

    def _clear_observation(self):
        self.observation = self.index_key = self.index = None

    def grant(self, token: str, target: Target, duration_ns: int):
        # Synthetic trusted provider event. Not accessible by parsing user text.
        with self.lock:
            if not isinstance(token, str) or not ID_RE.fullmatch(token) or token in self.used_tokens:
                return False
            if target != self.target or not 0 < duration_ns <= MAX_LEASE_NS:
                return False
            if len(self.used_tokens) >= MAX_SEEN:
                return False
            self.used_tokens.add(token)
            self.lease = Lease(token, target, self.now() + duration_ns)
            self.stopped = False
            self.generation += 1
            self._clear_observation()
            return True

    def event(self, event: str, target: Target | None = None):
        """Only explicit known invalidations. Unknown events also invalidate fail-closed."""
        with self.lock:
            self.generation += 1
            self._clear_observation()
            if target is not None and target != self.target:
                self.target = target
                self.stopped = True
                self.lease = None
            if event in ("STOP", "revocation", "app", "focus") or event not in EVENTS:
                self.stopped = True
                self.lease = None

    def publish(self, target: Target, generation: int, observed_ns: int,
                elements: tuple[Element, ...]):
        # Snapshot fetch is a synthetic provider, not a real capture or UIA adapter.
        with self.lock:
            now = self.now()
            if not self._authorized_target(target, now) or generation != self.generation:
                return False
            if observed_ns > now or now - observed_ns > MAX_SNAPSHOT_NS:
                return False
            if not isinstance(elements, tuple) or len(elements) > MAX_ELEMENTS:
                self._clear_observation()
                return False
            if any(not isinstance(e, Element) or not e.element_id or not e.label or
                   len(e.label) > 128 or len(e.element_id) > 128 or len(e.role) > 32
                   for e in elements):
                self._clear_observation()
                return False
            if len({e.element_id for e in elements}) != len(elements):
                self._clear_observation()
                return False
            digest = snapshot_digest(target, generation, elements)
            if self.observation is not None and observed_ns < self.observation.observed_ns:
                return False
            key = (target, generation, digest)
            if key != self.index_key:
                self.index = self.index_key = None
            self.observation = Snapshot(target, generation, observed_ns, digest, elements)
            return True

    def _authorized_target(self, target: Target, now: int):
        lease = self.lease
        if lease is not None and now >= lease.expires_ns:
            self.stopped = True
            self.lease = None
            self.generation += 1
            self._clear_observation()
            return False
        return bool(not self.stopped and lease is not None and
                    lease.target == self.target == target)

    def _gate(self, token: str, target: Target, now: int):
        if not self._authorized_target(target, now) or self.lease.token != token:
            return "authorization_denied"
        s = self.observation
        if s is None or s.target != target or s.generation != self.generation:
            return "no_fresh_observation"
        if not 0 <= now - s.observed_ns <= MAX_SNAPSHOT_NS:
            self._clear_observation()
            return "observation_expired"
        return None

    def _get_index(self, snapshot):
        # Only derived observation data. Every label includes hidden/disabled duplicates.
        key = (snapshot.target, snapshot.generation, snapshot.digest)
        if self.index_key != key:
            mutable = {}
            for element in snapshot.elements:
                mutable.setdefault(element.label, []).append(element)
            self.index = {label: tuple(items) for label, items in mutable.items()}
            self.index_key = key
            self.index_builds += 1
        return self.index

    @staticmethod
    def _eligible(matches):
        return (len(matches) == 1 and matches[0].role == "button" and
                matches[0].visible and matches[0].enabled)

    def route(self, request_id: str, token: str, target: Target, text: str,
              *, _test_between_lookup_and_commit=None):
        # Return only an inert proposal. No fallback executable function.
        with self.lock:
            if not isinstance(request_id, str) or not ID_RE.fullmatch(request_id):
                return deny("invalid_request_id")
            if request_id in self.seen:
                return deny("duplicate_request")
            if len(self.seen) >= MAX_SEEN:
                return deny("dedup_capacity_fail_closed")
            self.seen.add(request_id)
            reason = self._gate(token, target, self.now())
            if reason:
                return deny(reason)
            match = GRAMMAR.fullmatch(text) if isinstance(text, str) and len(text) <= 256 else None
            if not match:
                return deny("grammar_not_exact")
            label = match[1]
            snapshot = self.observation
            matches = self._get_index(snapshot).get(label, ())
            if not self._eligible(matches):
                return deny("label_missing_ambiguous_or_ineligible")
            element = matches[0]

        # Test seam only. Allows forcing a deterministic invalidation race.
        if _test_between_lookup_and_commit is not None:
            _test_between_lookup_and_commit()

        with self.lock:
            reason = self._gate(token, target, self.now())
            if reason:
                return deny(reason)
            if self.observation is not snapshot:
                return deny("observation_changed")
            matches = self._get_index(snapshot).get(label, ())
            if not self._eligible(matches) or matches[0] != element:
                return deny("element_changed")
            return Result("proposal_only", "exact_unique_button",
                          Proposal(request_id, target, snapshot.generation,
                                   snapshot.digest, element.element_id, label))

    def benchmark_drop_index(self):
        # Benchmark-only cold cache, NOT cold process or cold disk.
        with self.lock:
            self.index = self.index_key = None

