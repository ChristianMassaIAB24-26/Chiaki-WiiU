#!/usr/bin/env python3
"""Updating, with the real Wii U executable and the real GitHub: options, "Buscar actualizaciones", yes, close. The console's
system, its SD card and Aroma are simulated; the connection goes out through this computer.
   usage: actualizar.py <chiaki.elf>      an elf of an older version finds the published one and installs it:
          APP_FLAGS='-DAPP_VERSION="0.7.9"' ./build.sh app"""
import sys, struct, socket, select, time, hashlib, collections
from hilos import *
from ps4 import Net
CARD = '/vol/external01/'; HERE = 'wiiu/apps/chiaki/chiaki.wuhb'
bad = 0
def say(ok, what):
    global bad
    bad += not ok; print('ok  ' if ok else 'FAIL', what, flush=True)

class Internet(Net):
    """TCP goes to the real network. UDP, what the app uses to look for consoles and to wake its threads, stays here."""
    def __init__(s): s.ps4 = type('', (), {})(); super().__init__(s.ps4, False); s.where = []; s.offline = False
    def on___rplwrap_getaddrinfo(s, e, a):
        host = e.rs(a(0)); s.where.append(host)
        if s.offline: return 8
        p, q = e.alloc(64), e.alloc(32); s.sa(e, q, [int(x) for x in socket.gethostbyname(host).split('.')], 0)
        e.u.mem_write(p, struct.pack('>iiiiIIII', 0, 2, 1, 6, 16, 0, q, 0)); e.w32(a(3), p); return 0
    def on___rplwrap_connect(s, e, a):
        f = s.fd[a(0)]
        if not f['tcp']: return super().on___rplwrap_connect(e, a)
        _, port, ip = struct.unpack('>HH4s', e.u.mem_read(a(1), 8)); f['conn'] = (ip, port); f['real'] = socket.create_connection(('.'.join(map(str, ip)), port), 10); f['real'].setblocking(False)
        return s.fail(22)  # in progress, as any connection of a socket that does not block
    def on___rplwrap_socketclose(s, e, a):
        f = s.fd.get(a(0)); f and f.get('real') and f['real'].close(); return super().on___rplwrap_socketclose(e, a)
    def on___rplwrap_send(s, e, a):
        f = s.fd[a(0)]; f['real'].setblocking(True); f['real'].sendall(bytes(e.u.mem_read(a(1), a(2)))); f['real'].setblocking(False); return a(2)
    def on___rplwrap_recvfrom(s, e, a, addr=True):
        f = s.fd.get(a(0))
        if not f or not f.get('real'): return super().on___rplwrap_recvfrom(e, a, addr)
        if a(1) & 2047: return s.fail(12)
        try: d = f['real'].recv(a(2))
        except BlockingIOError: return s.fail(6)
        e.u.mem_write(a(1), d); return len(d)
    def select(s, e, a):  # what has arrived for real becomes "something to read"
        m = e.r32(a(1)) if a(1) else 0; mine = [f for fd, f in s.fd.items() if m >> fd & 1 and f.get('real')]
        real = super().select
        if not mine: return real(e, a)
        fd = next(k for k, f in s.fd.items() if f is mine[0]); stop = [k for k in s.fd if m >> k & 1 and k != fd]; r = a(1)
        tmo = e.r32(a(4)) * TICKS + e.r32(a(4) + 4) * TICKS // 10**6 if a(4) else None
        def ready():
            hit = [k for k in stop if s.fd[k]['q']]
            if select.select([mine[0]['real']], [], [], 0 if hit else 0.02)[0]: hit.append(fd)
            if hit: e.w32(r, sum(1 << k for k in hit)); return len(hit)
        e.w32(r, 0)
        return e.block(ready, tmo)

def use(elf, name, clock=0, offline=False, aroma=True, log=False):
    """One go with the updater: returns the console, its card and what happened."""
    print('==', name)
    b = Box(elf); b.live_log = log; b.net = net = Internet(); net.offline = offline; b.t = int((time.time() + clock - 946684800) * TICKS); b.rest = dict(closed=0, released=0)
    for n in b.sym:
        if n.startswith('texto_') and b.sym[n] < 0x10000000: b.hook(n, lambda e, a: 0)
    card = {HERE: b'WUHB the program that is running'}; files = {}
    def key(e, p): n = e.rs(p); assert n.startswith(CARD), n; return n[len(CARD):]
    def fopen(e, a):
        n, how = key(e, a(0)), e.rs(a(1))
        if how[0] == 'w': card[n] = b''
        elif n not in card: return 0
        h = 0x2000 + len(files); files[h] = [n, 0]; return h
    def fwrite(e, a): n = files[a(3)][0]; card[n] += bytes(e.u.mem_read(a(0), a(1) * a(2))); return a(2)
    def fread(e, a):
        f = files[a(3)]; d = card[f[0]][f[1]:f[1] + a(1) * a(2)]; f[1] += len(d); e.u.mem_write(a(0), d); return len(d) // a(1)
    def rename(e, a):
        x, y = key(e, a(0)), key(e, a(1))
        if x not in card or y in card or (x == HERE and not b.rest['released']): return -1  # in use, or already there: the card says no
        card[y] = card.pop(x); return 0
    for n, f in dict(fopen=fopen, fwrite=fwrite, fread=fread, rename=rename, remove=lambda e, a: 0 if card.pop(key(e, a(0)), None) is not None else -1,
                     fclose=lambda e, a: 0, fflush=lambda e, a: 0, mkdir=lambda e, a: 0, config_load=lambda e, a: 0).items(): b.hook(n, f)
    # Aroma's module, with its two functions
    slot = {'RL_GetPathOfRunningExecutable': 0xc0000fa0, 'RL_UnmountCurrentRunningBundle': 0xc0000fa8}
    for n, at in slot.items(): b.imp[at] = n
    def acquire(e, a): e.w32(a(1), 0x77); return 0 if aroma and e.rs(a(0)) == 'homebrew_rpx_loader' else -1
    def export(e, a): e.w32(a(3), slot.get(e.rs(a(2)), 0)); return 0 if e.rs(a(2)) in slot else -1
    def path(e, a): e.u.mem_write(a(0), HERE.encode()); return 0
    def unmount(e, a): b.rest['released'] += 1; return 0
    pad = [0]; was = [0]
    def vread(e, a): e.u.mem_write(a(1), struct.pack('>II', pad[0], pad[0] & ~was[0]) + bytes(0xa4)); was[0] = pad[0]; e.w32(a(3), 0); return 1
    def menu(e, a): b.rest['closed'] += 1; return 0
    for n, f in dict(OSDynLoad_Acquire=acquire, OSDynLoad_FindExport=export, RL_GetPathOfRunningExecutable=path, RL_UnmountCurrentRunningBundle=unmount, VPADRead=vread,
                     SYSLaunchMenu=menu, OSSetThreadPriority=lambda e, a: 1).items(): setattr(net, 'on_' + n, f)
    shown = []
    for n in ('ui_show_busy', 'ui_show_message', 'ui_show_question'): b.hook(n, lambda e, a: shown.append((e.rs(a(0)), e.rs(a(1)) if a(1) else '')) and None)
    ms = lambda: int(b.now() * 1000)
    def frame(sec):
        end = b.now() + sec
        while b.now() < end: b.go('input_read'); b.go('app_step', ms() >> 32, ms() & 0xffffffff); b.others_until(b.t + TICKS // 60)
    def press(k): pad[0] = k; frame(0.05); pad[0] = 0; frame(0.05)
    def until(texts, sec):
        end = b.now() + sec
        while b.now() < end and not any(shown and t in shown[-1][0] for t in texts): frame(0.2)
        return shown[-1][0] if shown else ''
    b.card, b.press, b.until, b.shown, b.frame = card, press, until, shown, frame
    b.go('__init_wut_socket'); b.go('log_early_init'); b.go('app_start', ms() >> 32, ms() & 0xffffffff); frame(0.2)
    press(0x8); press(0x200); press(0x8000)  # +, up, A
    return b

elf = sys.argv[1]; log = len(sys.argv) > 2
END = ('nueva:', 'ninguna', 'No se pudo')
try:
    b = use(elf, 'the real GitHub', log=log); t = time.time(); r = b.until(END, 120); print('   "%s" (%.0f s here)' % (r, time.time() - t)); print('  ', *[l for l in b.logs if 'update:' in l or 'https:' in l or 'aroma:' in l], sep='\n    ')
    if 'ninguna' in r: say(b.card[HERE].endswith(b'running'), 'this elf is already as new as the published one: nothing to install (build an older one to test that)')
    else:
        say('nueva:' in r, 'it finds the published version')
        b.press(0x8000); r = b.until(('Actualizado', 'No se pudo'), 600); say('Actualizado' in r, r + (' | ' + b.shown[-1][1] if 'No se' in r else ''))
        d = b.card.get(HERE, b''); print('   %s: %d bytes, SHA-256 %s' % (HERE, len(d), hashlib.sha256(d).hexdigest())); print('   servers asked:', ' > '.join(b.net.where))
        say(d[:4] == b'WUHB' and len(d) > 10**6 and [k for k in b.card if 'wuhb' in k] == [HERE], 'the new file is in the place of the old one and nothing else is left on the card')
        say(b.rest['closed'] == 0, 'it does not close by itself'); b.press(0x8000); say(b.rest['closed'] == 1, 'A closes it')
    print('   not simulated:', ' '.join(sorted(b.unknown)))
    for name, how, text in (('no Internet', dict(offline=True), 'Internet'), ("the console's clock says 2000", dict(clock=946684800 - time.time()), 'fecha'), ('opened without Aroma', dict(aroma=False), 'desde qué archivo')):
        b = use(elf, name, **how, log=log); r = b.until(END, 60); say('No se pudo' in r and text in b.shown[-1][1] and b.card[HERE].endswith(b'running'), r + ': ' + b.shown[-1][1])
except (Stop, UcError, AssertionError) as x: say(False, '%r at %x' % (x, b.u.reg_read(UC_PPC_REG_PC))); print('\n'.join(b.logs[-30:]), b.who())
sys.exit(bad != 0)
