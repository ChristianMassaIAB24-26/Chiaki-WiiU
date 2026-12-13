#!/usr/bin/env python3
"""The whole app, with all its threads, used as a person would: find a PS4, pair, connect, play and leave. It is the
real Wii U executable; the console's system and the PS4 are simulated.   usage: app.py <chiaki.elf> [log|- [file: only the bad Wi-Fi case, saves its chiaki.log]]"""
import sys, struct, collections
import vincular as V
from hilos import *
from ps4 import *
DEBUG_AT = 296  # offsetof(AppConfig, debug)
def say(ok, what):
    V.bad += not ok; print('ok  ' if ok else 'FAIL', what, flush=True)

def use(loopback, senkusha, rcvbuf, wifi, show):
    print('== 127.0.0.1 %s, line test %s, receive buffer %s, Wi-Fi %s' % ('works' if loopback else 'lost', 'answered' if senkusha else 'ignored', rcvbuf, 'that fails' if wifi else 'good'))
    b = Box(sys.argv[1]); b.live_log = show; ps4 = PS4(sys.argv[1], b); ps4.senkusha = senkusha; b.net = net = Net(ps4, loopback); net.rcvbuf = rcvbuf
    b.hook('chiaki_rpcrypt_init_regist', ps4.keys)
    for n in b.sym:
        if n.startswith('texto_') and b.sym[n] < 0x10000000: b.hook(n, lambda e, a: 0)
    def acc(e, a): e.u.mem_write(a(1), V.ACCOUNT); return 1
    b.hook('account_id_parse', acc)
    b.hook('mkdir', lambda e, a: 0); card = []; b.direct = collections.Counter()
    b.hook('fopen', lambda e, a: 0x1234 if e.rs(a(0)).endswith('chiaki.log') else 0)
    def wr(e, a): e.direct[e.cur.name] += 1; card.append(bytes(e.u.mem_read(a(0), a(1) * a(2)))); return a(2)
    b.hook('fwrite', wr); b.hook('fflush', lambda e, a: 0); b.hook('fclose', lambda e, a: 0)
    def settings(e, a): e.w32(a(0) + DEBUG_AT, 1); return 1
    b.hook('config_load', settings)
    pad = dict(hold=0); pics = []; bits = []; ax = dict(cb=0, pos=0, on=False, starts=0, dead=2 if rcvbuf == 'bound' else 0)  # dead: the first start is ignored, seen once on a real console
    def vread(e, a): e.u.mem_write(a(1), struct.pack('>I', pad['hold']) + bytes(0xa8)); e.w32(a(3), 0); return 1
    def setbits(e, a): bits.append(bytes(e.u.mem_read(a(1), a(2)))); return 0
    def execd(e, a): pics.append((a(1), bits[-1])); return 0xe4
    def axcb(e, a): ax['cb'] = a(0); return 0
    def axstate(e, a): ax['on'] = a(1) == 1; ax['starts'] += ax['on']; return 0
    def axpos(e, a): return ax['pos'] % 16384
    for n, f in dict(VPADRead=vread, H264DECSetBitstream=setbits, H264DECExecute=execd, AXRegisterFrameCallback=axcb, AXSetVoiceState=axstate, AXGetVoiceCurrentOffsetEx=axpos, AXIsInit=lambda e, a: 1,
                     AXGetInputSamplesPerSec=lambda e, a: 48000, AXAcquireVoice=lambda e, a: e.alloc(512)).items(): setattr(net, 'on_' + n, f)
    def irq():
        if ax['cb'] and ax['on']: ax['pos'] += 144 * (ax['starts'] > ax['dead']); b.spawn('AX', ax['cb'])
        b.at(0.003, irq)
    b.at(0.003, irq)
    step = [0]
    def frame(sec):
        end = b.now() + sec
        while b.now() < end:
            b.go('input_read'); ms = int(b.now() * 1000); b.go('app_step', 0 if False else ms >> 32, ms & 0xffffffff)
            t = b.t + TICKS // 60; b.main.done = False; b.turn_until(t)
    def turn_until(t):
        b.events.append((t, -1, lambda: None)); b.main.done = True
        while b.t < t: b.main.done = True; run(t)
    def run(t):
        ran = False
        for x in list(b.th):
            if x is b.main or x.start or x.done: continue
            ran |= b.step(x)
            if getattr(x, 'temp', False) and x.done: b.th.remove(x)
        due = sorted((e for e in b.events if e[0] <= b.t), key=lambda e: e[:2]); b.events = [e for e in b.events if e[0] > b.t]
        for e in due: e[2]()
        if ran or due: return
        b.t = max(b.t + 1, min([x.deadline for x in b.th if x.wait and not x.done and x is not b.main and x.deadline is not None] + [e[0] for e in b.events] + [t]))
    b.turn_until = turn_until
    ms = lambda: int(b.now() * 1000)
    seen = lambda t: any(t in l for l in b.logs)
    try:
        b.go('__init_wut_socket'); b.go('log_early_init'); b.go('app_start', ms() >> 32, ms() & 0xffffffff)
        frame(1.5); say(seen('host-type=PS4') and seen('-> ps4_10'), 'the PS4 is found and known as a PS4')
        b.go('start_pairing', 0, PIN, ms() >> 32, ms() & 0xffffffff); frame(2); say(seen('pairing: result 2'), 'paired')
        frame(3); c = bytes(b.u.mem_read(b.sym['consoles'], 0x808)); say(b'192.168.1.50' in c and b'ps4_10' in c and MORNING in c, 'the console list is intact after connecting')
        frame(32 if not senkusha else 6); say('stream accepted' in ps4.seen, 'stream negotiated: ' + '; '.join(dict.fromkeys(ps4.seen)))
        print('  ', next((l for l in b.logs if 'receive buffer' in l), 'no receive buffer'))
        want = [p for p in pics if p[1].endswith(b'\x85' * 900)]; say(len(pics) > 60 and bool(want), 'pictures reach the video decoder: %d' % len(pics))
        say(bool(pics) and pics[0][1].startswith(SPS + IDR), 'the first one carries the stream header and is complete')
        g = struct.unpack('>14I', b.u.mem_read(b.sym['g_stats'], 56)); print('   counters:', g); say(seen('first picture on screen'), 'and the screen')
        n = sum('wrong signature' in x for x in ps4.bad); say(not ps4.bad, 'everything the Wii U sends is valid' + (': %s' % collections.Counter(ps4.bad) if ps4.bad else ''))
        if ax['dead']:
            frame(1); d0 = struct.unpack('>9I', b.u.mem_read(b.sym['g_stats'], 36)); frame(2); d1 = struct.unpack('>9I', b.u.mem_read(b.sym['g_stats'], 36))
            say(seen('audio: the output is not moving') and d1[8] == d0[8] and d1[7] > d0[7] + 150, 'sound that did not start is started again (%d frames, %d dropped)' % (d1[7] - d0[7], d1[8] - d0[8]))
        if wifi:
            st = next(s for s in ps4.streams.values() if s.port == 9296)
            net.bad_wifi(True); n0 = len(pics); s0 = net.sent; frame(20); told = len(st.told); print('   20 s of bad Wi-Fi: %d pictures, %d reports and requests arrived, %d new pictures asked for, %.0f packets/s sent' % (len(pics) - n0, told, st.idrs, (net.sent - s0) / 20))
            net.bad_wifi(False); frame(3); n1 = len(pics); frame(3)
            say(len(pics) - n1 > 80, 'when the Wi-Fi is good again, so is the picture: %d pictures in 3 s' % (len(pics) - n1))
            say(not st.early, 'no message left waiting for a lost one (%d)' % len(st.early))
        st = next((s for s in ps4.streams.values() if s.port == 9296), None); a = len(st.hist) if st else 0
        pad['hold'] = 0x4000; frame(0.3); pad['hold'] = 0; frame(0.3); say(st and len(st.hist) > a, 'a button reaches the PS4: ' + (st.hist[-1][:6].hex() if st and st.hist else '-')); say(st and len(st.states) > 3, 'the sticks too (%d)' % (len(st.states) if st else 0))
        pad['hold'] = 0xc; frame(2.5); pad['hold'] = 0; frame(1); say('client says goodbye' in ps4.seen and b.r32(b.sym['mode']) == 0, 'leaving with - and + goes back to the menu')
        left = [t.name for t in b.th if not t.done and t is not b.main and 'writer' not in t.name]; say(not left, 'no thread left behind ' + str(left or ''))
    except (Stop, UcError, AssertionError) as x: say(False, '%r at %x in %s' % (x, b.u.reg_read(UC_PPC_REG_PC), b.name(max((v for v in b.sym.values() if v <= b.u.reg_read(UC_PPC_REG_PC)), default=0)))); print('   threads:', b.who())
    who = {k for k in b.direct if 'writer' not in k}; say(not who, 'only the log thread writes to the card (%d times, %d lines)' % (sum(b.direct.values()), b''.join(card).count(b'\n')) + (' but also: %s' % dict(b.direct) if who else ''))
    if len(sys.argv) > 3: open(sys.argv[3], 'wb').write(b''.join(card))
    b.unknown -= {'OSSetThreadCleanupCallback'}; print('   not simulated:', ' '.join(sorted(b.unknown)))
    if V.bad and not show: print('\n'.join('    ' + l for l in b.logs[-45:]))

show = len(sys.argv) > 2 and sys.argv[2] == 'log'
for lb, sk, rb, wf in ((False, True, 'ok', False), (False, True, 'ok', True), (True, True, 'bound', False), (False, True, 'none', False), (False, False, 'ok', False)):
    if len(sys.argv) < 4 or wf: use(lb, sk, rb, wf, show)
    if V.bad: sys.exit(1)
