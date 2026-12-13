#!/usr/bin/env python3
"""The whole app, with all its threads, used as a person would: find a PS4, pair, connect, play and leave. It is the
real Wii U executable; the console's system and the PS4 are simulated.   usage: app.py <chiaki.elf> [log|- [file: only the bad Wi-Fi case, saves its chiaki.log]]"""
import sys, struct, collections
import vincular as V
from hilos import *
from ps4 import *
DEBUG_AT = 296; RESOLUTION_AT = 280  # offsetof(AppConfig, debug), and resolution
def say(ok, what):
    V.bad += not ok; print('ok  ' if ok else 'FAIL', what, flush=True)

class Touches:
    """What the PS4 understands from the controller: each packet repeats the last events, newest first."""
    def __init__(s): s.log = []; s.n = 0
    def read(s, hist):
        new = []
        for h in hist[s.n:]:
            ev, i = [], 0
            while i < len(h):
                if h[i] in (0xc0, 0xd0): ev.append(('touch' if h[i] == 0xd0 else 'lift', h[i + 1], h[i + 2] << 4 | h[i + 3] >> 4, (h[i + 3] & 15) << 8 | h[i + 4])); i += 5
                elif h[i] != 0x80: break
                elif h[i + 1] in (0x91, 0xb1): ev.append(('press' if h[i + 1] == 0xb1 else 'release',)); i += 2
                else: i += 2 if h[i + 1] in range(0x8c, 0x92) or h[i + 1] >= 0xac else 3
            ev = ev[::-1]; k = next(k for k in range(min(len(ev), len(s.log)), -1, -1) if not k or s.log[-k:] == ev[:k]); s.log = (s.log + ev[k:])[-64:]; new += ev[k:]
        s.n = len(hist); return new
def fingers(st, pad, frame):
    """The GamePad's screen as the touchpad of the controller."""
    t = Touches(); t.read(st.hist)
    def go(*path):  # (x, y, seconds) with the finger on the screen, None = its place cannot be read
        frame(0.1)
        for x, y, sec in path: pad['touch'] = (x, y); frame(sec)
        pad['touch'] = None; frame(0.5); return t.read(st.hist)
    def kinds(r): return [k for i, k in enumerate(e[0] for e in r) if not i or r[i - 1][0] != k or k != 'touch']
    r = go((640, 360, 0.1)); say(kinds(r) == ['touch', 'press', 'release', 'lift'] and r[0][2:] == (960, 471), 'a tap clicks where it was tapped: %s' % (r,))
    r = go(*[(200 + 40 * i, 300, 0.034) for i in range(20)]); say(kinds(r) == ['touch', 'lift'] and r[0][2] == 300 and r[-1][2] == 1440 and len(r) > 15, 'sliding only touches: %s, %d positions from x=%d to %d' % (kinds(r), len(r) - 1, r[0][2], r[-1][2]))
    r = go((1200, 100, 0.9), (1000, 100, 0.2)); say(kinds(r) == ['touch', 'press', 'touch', 'release', 'lift'], 'a finger that stays still keeps it pressed, also if it then slides: %s' % kinds(r))
    r = go((300, 300, 0.1), (None, None, 0.05), (700, 300, 0.1)); say(kinds(r) == ['touch', 'lift'], 'a reading without a place does not lift the finger: %s' % kinds(r))
    r = go((1279, 719, 0.1)); say(r[0][2:] == (1918, 940), 'the corner is inside: %s' % (r[0],))

def use(loopback, senkusha, rcvbuf, wifi, show, asked=None, sends=None):
    """asked: the resolution in the options; sends: what the PS4 answers (None = the same)."""
    if asked: print('== %dp asked for, the PS4 sends %s' % (asked, '%dx%d' % sends if sends else 'that'))
    else: print('== 127.0.0.1 %s, line test %s, receive buffer %s, Wi-Fi %s' % ('works' if loopback else 'lost', 'answered' if senkusha else 'ignored', rcvbuf, 'that fails' if wifi else 'good'))
    b = Box(sys.argv[1]); b.live_log = show; ps4 = PS4(sys.argv[1], b); ps4.senkusha = senkusha; ps4.size = sends; b.net = net = Net(ps4, loopback); net.rcvbuf = rcvbuf
    b.hook('chiaki_rpcrypt_init_regist', ps4.keys)
    for n in b.sym:
        if n.startswith('texto_') and b.sym[n] < 0x10000000: b.hook(n, lambda e, a: 0)
    def acc(e, a): e.u.mem_write(a(1), V.ACCOUNT); return 1
    b.hook('account_id_parse', acc)
    b.hook('mkdir', lambda e, a: 0); card = []; b.direct = collections.Counter()
    b.hook('fopen', lambda e, a: 0x1234 if e.rs(a(0)).endswith('chiaki.log') else 0)
    def wr(e, a): e.direct[e.cur.name] += 1; card.append(bytes(e.u.mem_read(a(0), a(1) * a(2)))); return a(2)
    b.hook('fwrite', wr); b.hook('fflush', lambda e, a: 0); b.hook('fclose', lambda e, a: 0)
    def settings(e, a):
        e.w32(a(0) + DEBUG_AT, 1)
        if asked: e.w32(a(0) + RESOLUTION_AT, asked)
        return 1
    b.hook('config_load', settings)
    pad = dict(hold=0, touch=None); pics = []; bits = []; ax = dict(cb=0, pos=0, on=False, starts=0, dead=2 if rcvbuf == 'bound' else 0)  # dead: the first start is ignored, seen once on a real console
    def vread(e, a): e.u.mem_write(a(1), struct.pack('>I', pad['hold']) + bytes(0x52) + struct.pack('>H', pad['touch'] is not None) + bytes(0x54)); e.w32(a(3), 0); return 1
    def place(e, a): x, y = pad['touch'] or (None, None); e.u.mem_write(a(2), struct.pack('>HHHH', x or 0, y or 0, pad['touch'] is not None, 3 if x is None else 0)); return 0
    def surface(e, a):  # what GX2 works out for a texture whose lines are one after another
        w, h, f = e.r32(a(0) + 4), e.r32(a(0) + 8), 2 if e.r32(a(0) + 20) == 7 else 1; pitch = (w * f + 255 & ~255) // f; e.w32(a(0) + 0x3c, pitch); e.w32(a(0) + 0x20, pitch * h * f); e.w32(a(0) + 0x38, 256); return 0
    def setbits(e, a): bits.append(bytes(e.u.mem_read(a(1), a(2)))); return 0
    def execd(e, a): pics.append((a(1), bits[-1])); return 0xe4
    def axcb(e, a): ax['cb'] = a(0); return 0
    def axstate(e, a): ax['on'] = a(1) == 1; ax['starts'] += ax['on']; return 0
    def axpos(e, a): return ax['pos'] % 16384
    for n, f in dict(VPADRead=vread, VPADGetTPCalibratedPointEx=place, GX2CalcSurfaceSizeAndAlignment=surface, H264DECSetBitstream=setbits, H264DECExecute=execd, AXRegisterFrameCallback=axcb, AXSetVoiceState=axstate, AXGetVoiceCurrentOffsetEx=axpos, AXIsInit=lambda e, a: 1,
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
            b.others_until(b.t + TICKS // 60)
    ms = lambda: int(b.now() * 1000)
    seen = lambda t: any(t in l for l in b.logs)
    try:
        b.go('__init_wut_socket'); b.go('log_early_init'); b.go('app_start', ms() >> 32, ms() & 0xffffffff)
        frame(1.5); say(seen('host-type=PS4') and seen('-> ps4_10'), 'the PS4 is found and known as a PS4')
        b.go('start_pairing', 0, PIN, ms() >> 32, ms() & 0xffffffff); frame(2); say(seen('pairing: result 2'), 'paired')
        frame(3); c = bytes(b.u.mem_read(b.sym['consoles'], 0x808)); say(b'192.168.1.50' in c and b'ps4_10' in c and MORNING in c, 'the console list is intact after connecting')
        if sends and sends[1] > 720:
            frame(6); say(not pics and seen('too large'), 'a picture that does not fit is not decoded: ' + next(l for l in b.logs if 'the console sends' in l)); return
        frame(32 if not senkusha else 6); say('stream accepted' in ps4.seen, 'stream negotiated: ' + '; '.join(dict.fromkeys(ps4.seen)))
        print('  ', next((l for l in b.logs if 'receive buffer' in l), 'no receive buffer'))
        want = [p for p in pics if p[1].endswith(b'\x85' * 900)]; say(len(pics) > 60 and bool(want), 'pictures reach the video decoder: %d' % len(pics))
        say(bool(pics) and pics[0][1].startswith(ps4.header + IDR), 'the first one carries the stream header and is complete')
        g = struct.unpack('>14I', b.u.mem_read(b.sym['g_stats'], 56)); print('   counters:', g); say(seen('first picture on screen'), 'and the screen')
        t = b.r32(b.sym['play']); y, uv = [struct.unpack('>3I', b.u.mem_read(t + o + 4, 8) + b.u.mem_read(t + o + 0x3c, 4)) for o in (0, 0x9c)]; img = [b.r32(t + o + 0x24) for o in (0, 0x9c)]; vmax = struct.unpack('>f', b.u.mem_read(t + 0x158, 4))[0]
        w, h = sends or {480: (854, 480)}.get(asked, (1280, 720)); H = h + 15 & ~15; P = w + 255 & ~255
        say(y == (w, H, P) and uv == (w // 2, H // 2, P // 2) and img[1] - img[0] == P * H and abs(vmax - h / H) < 1e-6, 'the GPU reads it as it was decoded: %s, colour %s, %.1f%% of its height' % (y, uv, vmax * 100))
        if asked: say(seen('-> %d' % asked) or seen(' %dx%d@' % (854, 480)), next(l for l in b.logs if 'connecting:' in l)); say(seen('first picture on screen, %dx%d' % (w, h)), 'and says so')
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
        if st and not wifi and senkusha: fingers(st, pad, frame)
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
if len(sys.argv) < 4:
    for asked, sends in ((480, None), (480, (960, 540)), (480, (1280, 720)), (480, (1920, 1080))):
        use(False, True, 'ok', False, show, asked, sends)
        if V.bad: sys.exit(1)
