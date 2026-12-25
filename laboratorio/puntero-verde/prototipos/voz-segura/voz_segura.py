"""Salamanca Voz Segura V3: core local y sin dependencias de audio.

El controlador nunca abre hardware por si mismo. El backend es un contrato
inyectado; el unico backend distribuido en este laboratorio es sintetico.
No almacenar ni imprimir audio o transcripciones reales.
"""
from __future__ import annotations

from dataclasses import dataclass
from enum import Enum
import threading
import time
from typing import Any, Callable, Optional, Protocol


class State(str, Enum):
    IDLE = "Idle"
    OPENING = "Opening"
    CAPTURING = "Capturing"
    STOPPING = "Stopping"
    ERROR_BUSY = "ErrorResourceBusy"
    CLOSED = "Closed"


class Stop(str, Enum):
    RELEASE = "PTT_UP"
    CANCEL = "Cancel"
    FOCUS = "FocusLost"
    TIMEOUT = "Timeout"
    FAULT = "BackendError"
    CLOSE = "WindowClose"


class NoResourceAcquired(Exception):
    """Explicit receipt from an audited factory, NOT from open/start/decoder calls.

    The factory may raise this only when it has verified that there is no
    acquired resource, thread or callback left for this invocation. It must
    clean all partial acquisitions and verify that cleanup before signaling.
    A generic exception, invalid owner or None is never equivalent to this
    receipt. This is a provider contract, not independent hardware proof.
    """


def _valid_owner(owner: Any, methods: tuple[str, ...]) -> bool:
    return owner is not None and all(callable(getattr(owner, name, None))
                                     for name in methods)


class AudioBackend(Protocol):
    """Constructor/factory sin efectos: primero se obtiene un dueño de recursos.

    open/start reciben el token de corte. read tiene espera acotada nominal.
    Ante error parcial open/start, close sigue obligado a liberar lo adquirido.
    close() confirma éxito y closed() confirma cierre real, no sólo solicitud.
    No acceder a UI. El callback de una futura implementación debe invalidar
    y descartar audio en cuanto stop esté activado.
    """
    def open(self, stop: threading.Event) -> None: ...
    def start(self, stop: threading.Event) -> None: ...
    def read(self, stop: threading.Event, timeout: float) -> Optional[Any]: ...
    def abort(self) -> None: ...
    def close(self) -> bool: ...
    def closed(self) -> bool: ...


class Decoder(Protocol):
    """Sin salida externa. finish sólo tras cierre confirmado de audio."""
    def feed(self, block: Any) -> str: ...
    def finish(self) -> str: ...
    def close(self) -> bool: ...


@dataclass(frozen=True)
class Terminal:
    resources_closed: bool
    error_stage: Optional[str]
    final: Optional[str]


@dataclass(frozen=True)
class Snapshot:
    state: State
    generation: Optional[int]
    reason: Optional[Stop]
    caption: str
    final_caption: bool
    error_stage: Optional[str]
    worker_alive: bool
    resources_closed: bool
    can_start: bool
    can_destroy: bool


@dataclass
class _Session:
    generation: int
    stop: threading.Event
    reason: Optional[Stop] = None
    stage: str = "initial"
    worker: Optional[threading.Thread] = None
    watchdog: Optional[threading.Timer] = None
    terminal: Optional[Terminal] = None
    # Retener las referencias con cierre incierto: jamás ocultarlo al perderlas.
    backend: Optional[AudioBackend] = None
    decoder: Optional[Decoder] = None


class VoiceController:
    """A single owner for each session. UI consumes snapshots, not callbacks.

    All state and stop-reason changes are serialized. No lock held during
    potentially blocking backend calls, decoder calls, joins or waits.
    A backend call admitted immediately before stop may still be in flight:
    never advertise closure until it returns and verified cleanup completes.
    """
    def __init__(self, backend_factory: Callable[[], AudioBackend],
                 decoder_factory: Callable[[], Decoder], max_seconds: float = 15.0):
        if not 0 < max_seconds <= 120:
            raise ValueError("duracion invalida")
        self._backend_factory = backend_factory
        self._decoder_factory = decoder_factory
        self._max_seconds = max_seconds
        self._lock = threading.Lock()
        self._session: Optional[_Session] = None
        self._state = State.IDLE
        self._generation = 0
        self._closing = False
        self._caption = ""
        self._final_caption = False
        self._error_stage: Optional[str] = None
        self._last_reason: Optional[Stop] = None

    def _reap_locked(self) -> None:
        s = self._session
        if s is None or self._state == State.ERROR_BUSY:
            return
        if s.worker is not None and s.worker.is_alive():
            return
        if s.watchdog is not None and s.watchdog.is_alive():
            return
        # A terminal signal alone is insufficient: worker and timer must have exited.
        terminal = s.terminal
        if terminal is None or not terminal.resources_closed:
            self._state = State.ERROR_BUSY
            self._error_stage = terminal.error_stage if terminal else "worker_without_receipt"
            self._caption = ""
            self._final_caption = False
            self._last_reason = s.reason
            return
        self._error_stage = terminal.error_stage
        self._last_reason = s.reason
        if s.reason == Stop.RELEASE and terminal.error_stage is None and not self._closing:
            self._caption = terminal.final or ""
            self._final_caption = terminal.final is not None
        else:
            self._caption = ""
            self._final_caption = False
        self._session = None
        self._state = State.CLOSED if self._closing else State.IDLE

    def snapshot(self) -> Snapshot:
        with self._lock:
            self._reap_locked()
            s = self._session
            alive = bool(s and s.worker and s.worker.is_alive())
            closed = s is None and self._state in (State.IDLE, State.CLOSED)
            return Snapshot(self._state, s.generation if s else None,
                            s.reason if s else self._last_reason,
                            self._caption, self._final_caption, self._error_stage,
                            alive, closed, self._state == State.IDLE and closed and not self._closing,
                            self._state == State.CLOSED and closed)

    def start(self) -> Optional[int]:
        with self._lock:
            self._reap_locked()
            if self._closing or self._session is not None or self._state != State.IDLE:
                return None
            self._generation += 1
            s = _Session(self._generation, threading.Event())
            self._session = s
            self._state = State.OPENING
            self._caption = ""
            self._final_caption = False
            self._error_stage = None
            s.worker = threading.Thread(target=self._run, args=(s,), daemon=False,
                                        name="SalamancaVoiceWorker")
            try:
                # Watchdog independent of open/start/read/decoder blocking.
                s.watchdog = threading.Timer(self._max_seconds, self._on_timeout,
                                             args=(s.generation,))
                s.watchdog.daemon = True
                s.watchdog.start()
                s.worker.start()
            except Exception:
                if s.watchdog is not None:
                    s.watchdog.cancel()
                # No backend is acquired before the worker obtains the lock.
                self._request_locked(s, Stop.FAULT)
                # If thread startup was uncertain, retain ownership and fail closed.
                if not s.worker.is_alive():
                    s.terminal = Terminal(False, "thread_start", None)
                    self._reap_locked()
                return None
            return s.generation

    def _request_locked(self, s: _Session, reason: Stop) -> None:
        # Cancellation dominates ordinary release. Never downgrade a cancel.
        if self._session is not s or self._state == State.ERROR_BUSY:
            return
        if s.reason is None or (s.reason == Stop.RELEASE and reason != Stop.RELEASE):
            s.reason = reason
        s.stop.set()
        self._state = State.STOPPING
        if s.watchdog is not None:
            s.watchdog.cancel()
        if s.reason != Stop.RELEASE:
            self._caption = ""
            self._final_caption = False

    def stop(self, reason: Stop = Stop.RELEASE, generation: Optional[int] = None) -> bool:
        with self._lock:
            # Cancel may arrive after worker exit but before UI adopts its
            # terminal receipt. Apply the event to that still-owned generation
            # BEFORE reaping, or a final caption could be published too late.
            s = self._session
            if s is None or (generation is not None and generation != s.generation):
                return False
            if self._state == State.ERROR_BUSY:
                return False
            self._request_locked(s, reason)
            self._reap_locked()
            return True

    def _on_timeout(self, generation: int) -> None:
        with self._lock:
            s = self._session
            if s is not None and s.generation == generation and not s.stop.is_set():
                self._request_locked(s, Stop.TIMEOUT)

    def request_window_close(self) -> Snapshot:
        with self._lock:
            self._closing = True
            self._caption = ""
            self._final_caption = False
            if self._session is not None and self._state != State.ERROR_BUSY:
                self._request_locked(self._session, Stop.CLOSE)
            self._reap_locked()
            if self._session is None and self._state == State.IDLE:
                self._state = State.CLOSED
        return self.snapshot()

    def wait_worker(self, seconds: float) -> Snapshot:
        """For tests/CLI, never for a blocking GUI callback."""
        with self._lock:
            worker = self._session.worker if self._session else None
        if worker is not None and worker is not threading.current_thread():
            worker.join(max(0, seconds))
        return self.snapshot()

    def _enter(self, s: _Session, stage: str) -> bool:
        with self._lock:
            if self._session is not s or s.stop.is_set():
                return False
            s.stage = stage
            return True

    def _capture(self, s: _Session) -> bool:
        # Critical: recheck after start returned, not only before calling it.
        with self._lock:
            if self._session is not s or s.stop.is_set():
                return False
            self._state = State.CAPTURING
            return True

    def _publish_partial(self, generation: int, caption: str) -> bool:
        with self._lock:
            s = self._session
            if (s is None or s.generation != generation or s.stop.is_set()
                    or self._state != State.CAPTURING or self._closing):
                return False
            self._caption = caption
            self._final_caption = False
            return True

    def _mark_fault(self, s: _Session, stage: str) -> None:
        with self._lock:
            if self._session is s:
                self._error_stage = stage
                self._request_locked(s, Stop.FAULT)

    def _eligible_final(self, s: _Session) -> bool:
        with self._lock:
            return self._session is s and s.reason == Stop.RELEASE and not self._closing

    def _record_terminal(self, s: _Session, terminal: Terminal) -> None:
        with self._lock:
            if self._session is s:
                s.terminal = terminal
        # Intentionally not Idle here: snapshot/reap checks actual thread exit.

    def _run(self, s: _Session) -> None:
        backend = None
        decoder = None
        backend_uncertain = False
        decoder_uncertain = False
        start_attempted = False
        captured = False
        err = None
        final = None
        try:
            if not self._enter(s, "backend_factory"):
                return
            backend_uncertain = True
            try:
                candidate = self._backend_factory()
            except NoResourceAcquired:
                # Only a factory's explicit clean-failure receipt can discharge
                # uncertainty without a valid owner and verified close.
                backend_uncertain = False
                raise
            # Retain any returned candidate if it does not satisfy the contract.
            # Never infer closure from a malformed/partial owner.
            s.backend = candidate
            if not _valid_owner(candidate, ("open", "start", "read", "abort", "close", "closed")):
                raise TypeError("invalid backend owner")
            backend = candidate
            if not self._enter(s, "open"):
                return
            backend.open(s.stop)
            if not self._enter(s, "decoder_factory"):
                return
            decoder_uncertain = True
            try:
                candidate = self._decoder_factory()
            except NoResourceAcquired:
                decoder_uncertain = False
                raise
            s.decoder = candidate
            if not _valid_owner(candidate, ("feed", "finish", "close")):
                raise TypeError("invalid decoder owner")
            decoder = candidate
            if not self._enter(s, "start"):
                return
            start_attempted = True
            backend.start(s.stop)
            if not self._capture(s):
                return
            while self._enter(s, "read"):
                block = backend.read(s.stop, 0.08)
                # No audio returned by a late read is adopted after cutoff.
                if s.stop.is_set():
                    block = None
                    break
                if block is None:
                    continue
                if not self._enter(s, "decode"):
                    break
                # An admitted decode may return after stop; publication is guarded.
                captured = True
                try:
                    partial = decoder.feed(block)
                finally:
                    block = None
                self._publish_partial(s.generation, partial)
        except Exception:
            # Do not expose exception strings: a backend may include private paths/data.
            err = s.stage
            self._mark_fault(s, err)
        finally:
            with self._lock:
                if s.reason is None:
                    self._request_locked(s, Stop.CANCEL)
                else:
                    self._request_locked(s, s.reason)
            if backend is not None:
                # Even partial start may have activated a native resource.
                if start_attempted:
                    try:
                        backend.abort()
                    except Exception:
                        err = err or "abort"
                        self._mark_fault(s, err)
                try:
                    backend_uncertain = not (backend.close() is True and backend.closed() is True)
                except Exception:
                    backend_uncertain = True
                if backend_uncertain:
                    err = err or "close_unverified"
                    self._mark_fault(s, err)
                else:
                    s.backend = None
                    backend = None
            if decoder is not None:
                # Ordinary release authorizes one finalization, after audio close.
                # Cancel/focus/Escape/error/close never authorize a late caption.
                if captured and not backend_uncertain and err is None and self._eligible_final(s):
                    try:
                        final = decoder.finish()
                    except Exception:
                        err = "finalize"
                        self._mark_fault(s, err)
                try:
                    decoder_uncertain = decoder.close() is not True
                except Exception:
                    decoder_uncertain = True
                if decoder_uncertain:
                    err = err or "decoder_close_unverified"
                    self._mark_fault(s, err)
                else:
                    s.decoder = None
                    decoder = None
            if s.watchdog is not None:
                s.watchdog.cancel()
                # Join outside controller lock; do not leave a late timer owner.
                s.watchdog.join()
            closed = not backend_uncertain and not decoder_uncertain
            self._record_terminal(s, Terminal(closed, err, final if closed and err is None else None))
