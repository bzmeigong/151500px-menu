"""A Gradient Map editor lease on the existing MenuHost pipe."""

import asyncio
from collections import deque
from dataclasses import dataclass
import os
import re
import threading

from .gradient_map import trial_enabled as map_trial_enabled


_PROTOCOL = 1
_SCOPE_KEYS = {'session', 'owner', 'owner_pid', 'epoch', 'hwnd'}
_PEER_EVENTS = {'gradient.shared.ready', 'gradient.shared.state', 'gradient.shared.closed',
                'gradient.shared.armed', 'gradient.shared.lost', 'gradient.shared.refused',
                'gradient.update', 'gradient.apply', 'gradient.cancel'}
_DRAFT_EVENTS = {'gradient.update', 'gradient.apply', 'gradient.cancel'}
_TERMINAL_PHASES = {'closing', 'closed'}


def trial_enabled():
    return map_trial_enabled() and os.environ.get('PX_MENU_SHARED_GRADIENT_MAP_TRIAL') == '1'


def _uint(value, limit=2**64):
    return type(value) is int and 0 < value < limit


class SharedMapTransportError(RuntimeError):
    """The dock is unresolved or its transport disappeared."""


class SharedMapNotSent(SharedMapTransportError):
    """The bound menu changed before the pipe was touched."""


@dataclass(frozen=True)
class SharedMapHost:
    process: object
    hwnd: int
    pid: int
    session: str

    @classmethod
    def from_ready(cls, process, event):
        if event.get('type') != 'ready':
            return None
        advertised = event.get('shared_gradient_map')
        hwnd, pid = event.get('hwnd'), event.get('pid')
        if (not isinstance(advertised, dict) or set(advertised) != {'protocol', 'session'} or
                type(advertised['protocol']) is not int or advertised['protocol'] != _PROTOCOL or
                not _uint(hwnd) or not _uint(pid, 2**32) or pid != process.pid):
            return None
        session = advertised['session']
        if not isinstance(session, str) or re.fullmatch('[0-9a-f]{32}', session) is None:
            return None
        return cls(process, hwnd, pid, session)


class SharedMapDock:
    """Editor lifetime independent of the main stdin/stdout.

    The GradientEditor transaction owns Photoshop results and decides when
    to send a terminal state. A closed receipt only releases the native dock.
    """

    def __init__(self, bridge, host, owner, owner_pid, epoch, generation):
        self._bridge = bridge
        self._host = host
        self._scope = {'session':host.session, 'owner':owner, 'owner_pid':owner_pid, 'epoch':epoch, 'hwnd':0}
        self.generation = generation
        self.loop = asyncio.get_running_loop()
        self._changed = asyncio.Event()
        self._events = deque()
        self._fault = None
        self._phase = 'opening'
        self._sent_phase = None
        self._arm_sent = False
        self._armed = False

    @property
    def hwnd(self):
        return self._scope['hwnd']

    async def wait_ready(self, timeout=3):
        await asyncio.wait_for(self._wait_for(lambda: self.hwnd), timeout)
        if self._phase == 'closed':
            raise SharedMapTransportError('The shared Gradient Map dock has closed')
        return self.hwnd

    def is_live(self):
        return (self._armed and self._fault is None and self._phase != 'closed' and
                self._bridge._is_peer(self._host, self._scope, self.generation, visible=True))

    async def arm(self, timeout=3):
        if not self.hwnd or self._phase != 'editing' or self._fault or self._arm_sent:
            raise SharedMapTransportError('The shared Gradient Map dock cannot be armed')
        self._arm_sent = True
        await self._send({'type':'gradient.arm'})
        await asyncio.wait_for(self._wait_for(lambda: self._armed), timeout)

    async def wait_closed(self, timeout=3):
        await asyncio.wait_for(self._wait_for(lambda: self._phase == 'closed'), timeout)

    async def next_event(self):
        await self._wait_for(lambda: self._events or self._phase == 'closed')
        return self._events.popleft() if self._events else None

    async def _wait_for(self, predicate):
        while True:
            self._changed.clear()
            if self._fault is not None:
                raise SharedMapTransportError(self._fault)
            if predicate():
                return
            await self._changed.wait()

    def _lost(self, reason):
        if self._phase != 'closed' and self._fault is None:
            self._fault = reason
            self._changed.set()

    async def request_close(self):
        if self._phase not in ('editing', 'error') or self._fault:
            return False
        self._phase = 'close_requested'
        await self._send({'type':'gradient.close'})
        return True

    async def send_state(self, phase, *, ack=False, message=''):
        if (phase not in ('editing','applying','error','closing','closed') or type(ack) is not bool or
                not isinstance(message, str) or len(message)>1000):
            raise ValueError('Invalid shared Gradient Map state')
        if (not self.hwnd or self._phase == 'closed' or self._sent_phase in _TERMINAL_PHASES or
                self._fault or (phase == 'editing' and self._phase not in ('editing','error'))):
            raise SharedMapTransportError('The shared Gradient Map state is no longer current')
        self._sent_phase = phase
        await self._send({'type':'gradient.state', 'phase':phase, 'ack':ack, 'message':message})

    async def _send(self, event):
        packet = {**event, 'map_mode':True, 'map_generation':self.generation, 'shared_dock':dict(self._scope)}
        try:
            sent = await asyncio.to_thread(self._bridge._send_current, self, packet)
        except SharedMapNotSent:
            if self._phase == 'opening':
                self._bridge._release(self)
            raise
        except asyncio.CancelledError:
            self._lost('Shared Gradient Map dispatch was interrupted; its outcome is unknown')
            raise
        except (OSError, ValueError) as error:
            self._lost('Shared Gradient Map packet was not confirmed; its outcome is unknown')
            raise SharedMapTransportError(self._fault) from error
        if not sent:
            self._lost('Shared Gradient Map packet was not confirmed; its outcome is unknown')
            raise SharedMapTransportError(self._fault)

    def _accept(self, event):
        if self._fault or event.get('map_mode') is not True or type(event.get('map_generation')) is not int or (
                event['map_generation'] != self.generation):
            return
        scope = event.get('shared_dock')
        if not isinstance(scope, dict) or set(scope) != _SCOPE_KEYS:
            return
        for key in ('owner', 'owner_pid', 'epoch'):
            if type(scope[key]) is not int or scope[key] != self._scope[key]:
                return
        hwnd = scope['hwnd']
        if scope['session'] != self._scope['session']:
            return
        kind = event['type']
        if kind == 'gradient.shared.refused':
            if (self._phase in ('opening', 'editing') and not self._armed and type(hwnd) is int and hwnd == 0 and
                    (not self.hwnd or self._bridge._is_closed(self.hwnd))):
                self._bridge._release(self)
                self._lost('The verified MenuHost refused the shared Gradient Map dock before opening')
            return
        if not _uint(hwnd) or hwnd in (self._host.hwnd, scope['owner']):
            return
        if self._phase == 'opening':
            if (kind == 'gradient.shared.ready' and _uint(event.get('vertices')) and
                    self._bridge._is_peer(self._host, scope, self.generation, visible=True)):
                self._scope = dict(scope)
                self._phase = 'editing'
                self._changed.set()
            return
        if hwnd != self.hwnd:
            return
        if kind == 'gradient.shared.lost':
            if self._bridge._is_closed(hwnd):
                # Visual loss is never proof of a Photoshop write or rollback.
                self._bridge._release(self)
                self._lost('The shared Gradient Map dock was lost before an exact close receipt')
            return
        if kind == 'gradient.shared.closed':
            if (self._sent_phase in _TERMINAL_PHASES and event.get('phase') == self._sent_phase and
                    self._bridge._is_closed(hwnd)):
                self._phase = 'closed'
                self._bridge._release(self)
                self._changed.set()
            return
        if not self._bridge._is_peer(self._host, scope, self.generation):
            return
        if kind == 'gradient.shared.armed':
            if self._arm_sent and self._phase == 'editing':
                self._armed = True
                self._changed.set()
            return
        if kind == 'gradient.shared.state':
            phase = event.get('phase')
            if phase is not None and phase == self._sent_phase and phase not in _TERMINAL_PHASES:
                self._sent_phase = None
                if phase == 'error' or phase == 'editing' and self._phase == 'error':
                    self._phase = phase
            return
        if (kind not in _DRAFT_EVENTS or not self._armed or self._sent_phase in _TERMINAL_PHASES or
                not isinstance(event.get('draft'), dict) or type(event.get('pointerReleased')) is not bool):
            return
        if kind == 'gradient.cancel':
            if self._phase not in ('editing', 'error', 'close_requested'):
                return
            self._phase = 'cancelling'
        elif self._phase != 'editing':
            return
        elif kind == 'gradient.apply':
            self._phase = 'applying'
        if len(self._events) == 16:
            self._lost('Shared Gradient Map editor stopped consuming its event stream')
            return
        self._events.append(event)
        self._changed.set()


class SharedMapIpc:
    """Associate at most one pending or active dock with a verified MenuHost."""

    def __init__(self, send, is_peer, is_closed):
        self._send = send
        self._is_peer = is_peer
        self._is_closed = is_closed
        self._lock = threading.Lock()
        self._host = None
        self._dock = None
        self._generations = set()

    def attach(self, host):
        if not isinstance(host, SharedMapHost):
            return False
        with self._lock:
            if self._host is not None:
                return False
            self._host = host
            self._generations.clear()
            return True

    def supports(self, process):
        with self._lock:
            return self._host is not None and self._host.process is process

    def busy(self, process):
        with self._lock:
            return self._dock is not None and self._dock._host.process is process

    def unresolved(self):
        with self._lock:
            return self._dock is not None

    async def open(self, process, owner, owner_pid, epoch, generation, draft, base, *, target=None):
        if (not _uint(owner) or not _uint(owner_pid, 2**32) or not _uint(epoch, 2**53) or
                not _uint(generation, 2**53) or not isinstance(draft, dict) or not isinstance(base, dict)):
            raise ValueError('Invalid shared Gradient Map identity or draft')
        with self._lock:
            host = self._host
            if host is None or host.process is not process:
                return None
            if self._dock is not None:
                raise SharedMapTransportError('A shared Gradient Map editor still owns the pipe route')
            if generation in self._generations:
                raise SharedMapTransportError('This shared Gradient Map generation was already reserved')
            self._generations.add(generation)
            dock = self._dock = SharedMapDock(self, host, owner, owner_pid, epoch, generation)
        packet = {'type':'gradient.open', 'phase':'editing', 'draft':draft, 'base':base}
        if target is not None:
            packet['target'] = target
        await dock._send(packet)
        return dock

    def _send_current(self, dock, event):
        with self._lock:
            if self._dock is not dock or self._host is not dock._host:
                raise SharedMapNotSent("The owning MenuHost changed before dispatch")
            process = dock._host.process
        return self._send(process, event)

    def _release(self, dock):
        with self._lock:
            if self._dock is dock:
                self._dock = None

    def ingest(self, process, event):
        kind = event.get('type')
        if not isinstance(kind, str) or kind not in _PEER_EVENTS or 'shared_dock' not in event:
            return False
        with self._lock:
            dock = self._dock
        if dock is not None and dock._host.process is process:
            self._schedule(dock.loop, self._accept_current, dock, event)
        return True

    def _accept_current(self, dock, event):
        with self._lock:
            active = self._dock is dock
        if active:
            dock._accept(event)

    def eof(self, process):
        with self._lock:
            if self._host is None or self._host.process is not process:
                return
            self._host = None
            dock = self._dock
        if dock is not None:
            # EOF follows all earlier packets from the same reader thread.
            self._schedule(dock.loop, self._ordered_eof, dock)

    def _ordered_eof(self, dock):
        self._release(dock)
        dock._lost('The owning MenuHost pipe ended before an exact close receipt')

    @staticmethod
    def _schedule(loop, callback, *args):
        try:
            loop.call_soon_threadsafe(callback, *args)
        except RuntimeError:
            if not loop.is_closed():
                raise
