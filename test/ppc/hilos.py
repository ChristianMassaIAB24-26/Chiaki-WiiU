"""Threads, locks, timers and time for the simulated Wii U. One thread runs until it has to wait; when all wait, the
clock jumps to the next thing due, so minutes of use take seconds."""
import struct, os
from emu import *
TICKS = 62156250

class Th:
    def __init__(s, name): s.name = name; s.ctx = None; s.wait = None; s.deadline = None; s.late = 0; s.r3 = None; s.done = False; s.exit = 0; s.ptr = 0; s.start = None; s.tls = {}

class Box(Emu):
    def __init__(s, path):
        super().__init__(path); s.th = []; s.mx = {}; s.alarms = {}; s.udata = {}; s.events = []; s.cur = None; s.conds = {}; s.logs = []; s.stacks = 0x2f000000
        s.u.mem_map(0x2e000000, 0x1000000); s.main = Th('main'); s.main.ptr = s.alloc(0x800, 16); s.main.start = None; s.th.append(s.main); s.switches = 0; s.live_log = False
    def now(s): return s.t / TICKS
    def at(s, sec, fn): s.events.append((s.t + int(sec * TICKS), len(s.events), fn))
    def block(s, pred, timeout=None, late=0):
        """Suspends the running thread until pred() is not None (its value is returned) or the timeout."""
        v = pred()
        if v is not None: return v
        c = s.cur; c.wait = pred; c.deadline = None if timeout is None else s.t + max(int(timeout), 0); c.late = late; s.parked = True; return 0
    def lock(s, m, th):
        o = s.mx.get(m)
        if o is None: s.mx[m] = [th, 1]; return 0
        if o[0] is th: o[1] += 1; return 0
    def unlock(s, m):
        o = s.mx.get(m)
        if o is None or o[0] is not s.cur: raise Stop('%s unlocks %x held by %s' % (s.cur.name, m, o and o[0].name))
        o[1] -= 1
        if not o[1]: del s.mx[m]
    def on_import(s, u, addr, size, _):
        n = (s.imp.get(addr) or '?').lstrip('*'); a = s.arg; r = None; s.parked = False; c = s.cur
        if n in ('OSFastMutex_Lock', 'OSLockMutex'): m = a(0); r = s.block(lambda: s.lock(m, c))
        elif n in ('OSFastMutex_Unlock', 'OSUnlockMutex'): s.unlock(a(0)); r = 0
        elif n in ('OSFastMutex_TryLock', 'OSTryLockMutex'): r = 1 if s.lock(a(0), c) == 0 else 0
        elif n == 'OSFastCond_Wait':
            k, m = a(0), a(1); o = s.mx.get(m)
            if not o or o[0] is not c: raise Stop('cond wait without the mutex')
            depth = o[1]; del s.mx[m]; tok = [False]; s.conds.setdefault(k, []).append(tok)
            def woke():
                if tok[0] and m not in s.mx: s.mx[m] = [c, depth]; return 0
            r = s.block(woke)
        elif n == 'OSFastCond_Signal':
            for t in s.conds.pop(a(0), []): t[0] = True
            r = 0
        elif n == 'OSSleepTicks': r = s.block(lambda: None, a(0) << 32 | a(1))
        elif n == 'OSSetAlarmUserData': s.udata[a(0)] = a(1); r = 0
        elif n == 'OSGetAlarmUserData': r = s.udata.get(a(0), 0)
        elif n == 'OSSetAlarm':
            al, cb = a(0), a(4); key = object(); s.alarms[al] = key
            s.at((a(2) << 32 | a(3)) / TICKS, lambda: s.alarms.get(al) is key and s.spawn('alarm', cb, al, 0)); r = 1
        elif n == 'OSCancelAlarm': s.alarms.pop(a(0), None); r = 1
        elif n == 'OSCreateThread':
            t = Th('%s' % s.name(a(1))); t.ptr = a(0); t.start = (a(1), a(2), a(3), a(4)); s.th.append(t); r = 1
        elif n == 'OSResumeThread':
            t = s.find(a(0))
            if t and t.start: f, x, y, sp = t.start; t.start = None; s.boot(t, f, x, y, sp)
            r = 0
        elif n == 'OSJoinThread':
            t, out = s.find(a(0)), a(1)
            def joined():
                if t is None: return 0
                if t.done:
                    if out: s.w32(out, t.exit)
                    return 1
            r = s.block(joined)
        elif n == 'OSGetCurrentThread': r = c.ptr
        elif n == 'OSGetThreadSpecific': r = c.tls.get(a(0), 0)
        elif n == 'OSSetThreadSpecific': c.tls[a(0)] = a(1); r = 0
        elif n == 'OSReport':
            t = s.rs(a(1)) if s.rs(a(0)) == '%s' else s.rs(a(0)); s.logs.append(t.rstrip()); r = 0
            if s.live_log: print('   ', s.logs[-1])
        elif n == '__rplwrap_select': r = s.net.select(s, a)
        if r is None: return super().on_import(u, addr, size, _)
        u.reg_write(UC_PPC_REG_PC, u.reg_read(UC_PPC_REG_LR)); u.reg_write(R(3), r & 0xffffffff)
        if s.parked: u.emu_stop()
    def name(s, f):
        if not hasattr(s, 'rev'): s.rev = {v: k for k, v in s.sym.items() if v < 0x10000000}
        return s.rev.get(f, hex(f))
    def find(s, p): return next((t for t in s.th if t.ptr == p), None)
    def boot(s, t, f, x, y, sp=0):
        if not sp: s.stacks -= 0x10000; sp = s.stacks
        save = s.u.context_save(); sp = (sp & ~15) - 0x40; s.w32(sp, 0)
        s.u.reg_write(R(1), sp); s.u.reg_write(R(3), x); s.u.reg_write(R(4), y); s.u.reg_write(UC_PPC_REG_LR, STOP); s.u.reg_write(UC_PPC_REG_PC, f)
        t.ctx = s.u.context_save(); s.u.context_restore(save)
    def spawn(s, name, f, x=0, y=0):
        t = Th(name); t.ptr = s.alloc(0x800, 16) if not getattr(s, 'irq', None) else s.irq; s.irq = t.ptr; t.temp = True
        s.irqsp = getattr(s, 'irqsp', None) or s.alloc(0x10000, 16) + 0x10000; s.boot(t, f, x, y, s.irqsp); s.th.insert(0, t); return t
    def step(s, t):
        v = None
        if t.wait:
            v = t.wait()
            if v is None:
                if t.deadline is None or s.t < t.deadline: return False
                v = t.late
            t.wait = None
        s.cur = t; s.u.context_restore(t.ctx)
        if v is not None: s.u.reg_write(R(3), v & 0xffffffff)
        pc = s.u.reg_read(UC_PPC_REG_PC); s.switches += 1
        s.u.emu_start(pc, STOP); pc = s.u.reg_read(UC_PPC_REG_PC); t.ctx = s.u.context_save()
        if pc == STOP: t.done = True; t.exit = s.u.reg_read(R(3))
        elif not t.wait: raise Stop('%s stopped at %x' % (t.name, pc))
        return True
    def go(s, f, *args, limit=120):
        """Calls a function in the main thread and lets everything else run until it returns."""
        m = s.main; m.done = False; m.wait = None; s.boot(m, s.sym[f] if isinstance(f, str) else f, 0, 0, STACK - 0x100)
        keep = s.u.context_save(); s.u.context_restore(m.ctx)
        for i, v in enumerate(args): s.u.reg_write(R(3 + i), v & 0xffffffff)
        m.ctx = s.u.context_save(); s.u.context_restore(keep); end = s.now() + limit
        while not m.done: s.turn(end)
        return m.exit
    def turn(s, end):
        ran = False
        for t in list(s.th):
            if t.start or t.done: continue
            ran |= s.step(t)
            if getattr(t, 'temp', False) and t.done: s.th.remove(t)
            if s.main.done: return
        s.th = [t for t in s.th if not t.done or not getattr(t, 'temp', False)]
        if any(e[0] <= s.t for e in s.events):
            due = sorted(e for e in s.events if e[0] <= s.t); s.events = [e for e in s.events if e[0] > s.t]
            for e in due: e[2]()
            return
        if ran: return
        nxt = [t.deadline for t in s.th if t.wait and not t.done and t.deadline is not None] + [e[0] for e in s.events]
        if not nxt or s.now() > end: raise Stop('stuck: ' + s.who())
        s.t = max(s.t + 1, min(nxt))
    def who(s): return '; '.join('%s%s' % (t.name, ' (waiting%s)' % ('' if t.deadline is None else ' %.3fs' % ((t.deadline - s.t) / TICKS)) if t.wait else '') for t in s.th if not t.done)
    def others_until(s, t):
        """Between two frames: the main thread is doing nothing, the others work until the clock says t."""
        s.main.done = True
        while s.t < t:
            ran = False
            for x in list(s.th):
                if x is s.main or x.start or x.done: continue
                ran |= s.step(x)
                if getattr(x, 'temp', False) and x.done: s.th.remove(x)
            due = sorted((e for e in s.events if e[0] <= s.t), key=lambda e: e[:2]); s.events = [e for e in s.events if e[0] > s.t]
            for e in due: e[2]()
            if not ran and not due: s.t = max(s.t + 1, min([x.deadline for x in s.th if x.wait and not x.done and x is not s.main and x.deadline is not None] + [e[0] for e in s.events] + [t]))
