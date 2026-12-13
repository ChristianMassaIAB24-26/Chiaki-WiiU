"""A made-up PS4 for the simulation: discovery, pairing, session, control channel and stream (one client)."""
import struct, os, json, base64, hashlib, random, hmac as H
from emu import *
import vincular as V
PIN, REGKEY, MORNING = 12345678, b'12345678', bytes(range(16))
P = 2**256 - 2**32 - 977; G = (0x79BE667EF9DCBBAC55A06295CE870B07029BFCDB2DCE28D959F2815B16F81798, 0x483ADA7726A3C4655DA4FBFC0E1108A8FD17B448A68554199C47D08FFB10D4B8)
def add(p, q):
    if p is None: return q
    if q is None: return p
    if p[0] == q[0] and (p[1] + q[1]) % P == 0: return None
    l = (3 * p[0] ** 2 * pow(2 * p[1], -1, P) if p == q else (q[1] - p[1]) * pow(q[0] - p[0], -1, P)) % P
    x = (l * l - p[0] - q[0]) % P; return x, (l * (p[0] - x) - p[1]) % P
def mul(k, p):
    r = None
    while k: r = add(r, p) if k & 1 else r; p = add(p, p); k >>= 1
    return r
raw = lambda p: b'\4' + p[0].to_bytes(32, 'big') + p[1].to_bytes(32, 'big')
def vi(n):
    o = b''
    while True:
        o += bytes([n & 127 | (128 if n > 127 else 0)]); n >>= 7
        if not n: return o
def pb(*f):  # (number, int | bytes)
    return b''.join(vi(k << 3) + vi(v) if isinstance(v, int) else vi(k << 3 | 2) + vi(len(v)) + v for k, v in f)
def unpb(b):
    o, i = {}, 0
    def num():
        nonlocal i; n = s = 0
        while True:
            c = b[i]; i += 1; n |= (c & 127) << s; s += 7
            if c < 128: return n
    while i < len(b):
        t = num(); k, w = t >> 3, t & 7
        if w == 0: v = num()
        elif w == 2: n = num(); v = b[i:i + n]; i += n
        else: v = b[i:i + (4 if w == 5 else 8)]; i += len(v)
        o[k] = v
    return o
# a real one, from Chiaki's tests: 1920x1080
SPS = bytes.fromhex('00000001674d4032918a01e0089f97016a020202800003e90001d4c044d0f1f15000000001 68ee3c80'.replace(' ', ''))
def sps(w, h):
    """The stream header for another size: high profile, as a PS4 might send it."""
    out = []
    def u(v, n): out.extend(v >> i & 1 for i in reversed(range(n)))
    def ue(v): n = (v + 1).bit_length(); u(0, n - 1); u(v + 1, n)
    u(100, 8); u(0, 8); u(41, 8); ue(0); ue(1); ue(0); ue(0); u(0, 2); ue(4); ue(2); ue(1); u(0, 1); mw, mh = (w + 15) // 16, (h + 15) // 16; ue(mw - 1); ue(mh - 1); u(1, 1); u(1, 1)
    cr, cb = mw * 16 - w, mh * 16 - h; u(bool(cr or cb), 1)
    if cr or cb: ue(0); ue(cr // 2); ue(0); ue(cb // 2)
    u(0, 1); u(1, 1); out += [0] * (-len(out) % 8)
    raw = bytes(int(''.join(map(str, out[i:i + 8])), 2) for i in range(0, len(out), 8)); esc, z = bytearray(), 0
    for c in raw:
        if z >= 2 and c <= 3: esc.append(3); z = 0
        esc.append(c); z = z + 1 if c == 0 else 0
    return b'\0\0\0\1\x67' + bytes(esc) + SPS[-8:]
IDR = bytes.fromhex('000000016588808 21f0049ee0329fff87f884644 7717e76db3ad3819745af151'.replace(' ', ''))
PFR = bytes.fromhex('00000001419a04443f415bf465b43e1ad3a0281f83630ec2fc9d7ac7c47df918')

class Net(V.Net):
    def __init__(s, ps4, loopback): super().__init__(loopback, None); s.ps4 = ps4; ps4.net = s; s.sent = 0; s.loss = s.nobuf = 0; s.rnd = random.Random(7)
    def bad_wifi(s, on, loss=0.1, nobuf=0.03): s.loss, s.nobuf = (loss, nobuf) if on else (0, 0)
    def select(s, e, a):
        ps = [(e.r32(p) if p else 0, p, k) for k, p in enumerate((a(1), a(2), a(3)))]
        def ready():
            n, out = 0, []
            for m, p, k in ps:
                r = 0
                for fd, f in s.fd.items():
                    if m >> fd & 1 and ((k == 0 and (f['q'] or f['inp'])) or (k == 1 and f['tcp'])): r |= 1 << fd; n += 1
                out.append((p, r))
            if n:
                for p, r in out: p and e.w32(p, r)
                return n
        tmo = e.r32(a(4)) * V.TICKS + e.r32(a(4) + 4) * V.TICKS // 10**6 if a(4) else None
        if ready() is None:
            for m, p, k in ps: p and e.w32(p, 0)
        return e.block(ready, tmo)
    def on___rplwrap_getaddrinfo(s, e, a): return 8
    def on___rplwrap_connect(s, e, a):
        r = super().on___rplwrap_connect(e, a); f = s.fd[a(0)]; f['e'] = e; return r
    def on___rplwrap_send(s, e, a):
        f = s.fd[a(0)]; d = bytes(e.u.mem_read(a(1), a(2))); s.sent += 1; port = f['conn'][1]
        if f['tcp']: f['out'] += d; s.ps4.tcp(f, port)
        elif port in (9296, 9297) and s.rnd.random() < s.nobuf: return s.fail(1)  # no buffer space
        elif port in (9296, 9297) and s.rnd.random() < s.loss: pass
        else: s.ps4.udp(f, port, d)
        return len(d)
    def on___rplwrap_sendto(s, e, a):
        _, port, ip = struct.unpack('>HH4s', e.u.mem_read(a(4), 8)); d = bytes(e.u.mem_read(a(1), a(2)))
        if ip[0] == 127: return super().on___rplwrap_sendto(e, a)
        if port == 987 and d.startswith(b'SRCH'):
            f = s.fd[a(0)]; f['conn'] = (bytes([192, 168, 1, 50]), 987)
            f['q'].append(b'HTTP/1.1 200 Ok\nhost-id:AABBCCDDEEFF\nhost-type:PS4\nhost-name:PS4-prueba\nhost-request-port:997\ndevice-discovery-protocol-version:00020020\nsystem-version:14020001\n')
        return a(2)
    def on___rplwrap_recvfrom(s, e, a, addr=True):
        f = s.fd.get(a(0))
        if f is None: return s.fail(9)
        if not f['tcp'] and not f['q'] and not f['nb']: raise Stop('blocking receive with nothing there')
        return super().on___rplwrap_recvfrom(e, a, addr)

class PS4:
    def __init__(s, elf, box):
        s.size = None; s.header = SPS  # size: what it sends, whatever it is asked for
        s.x = Emu(elf); s.box = box; s.nonce = os.urandom(16); s.seen = []; s.bad = []; s.streams = {}; s.crypt = None; s.auth = None; s.senkusha = True
    def note(s, t): s.seen.append(t)
    def mem(s, b, n=0): p = s.x.alloc(max(len(b), n) + 64, 64); s.x.u.mem_write(p, bytes(b)); return p
    def keys(s, e, a):  # the PIN on the PS4's screen gives both the same keys
        s.crypt = s.x.alloc(256); s.x.call('chiaki_rpcrypt_init_regist', s.crypt, a(1), s.mem(e.u.mem_read(a(2), 16)), a(3), PIN)
    def rp(s, which, crypt, counter, d):
        p = s.mem(d); s.x.call('chiaki_rpcrypt_' + which, crypt, 0, 0, counter, p, p, len(d)); return bytes(s.x.u.mem_read(p, len(d)))
    def tcp(s, f, port):
        d = f['out']
        if f.get('ctrl'): return s.ctrl(f)
        if b'\r\n\r\n' not in d: return
        head, body = d.split(b'\r\n\r\n', 1)
        n = int([l for l in head.split(b'\r\n') if l.lower().startswith(b'content-length')][0].split(b':')[1])
        if len(body) < n: return
        f['out'] = b''; ok = b'HTTP/1.1 200 OK\r\n'; hdr = dict(l.split(b': ', 1) for l in head.split(b'\r\n')[1:] if b': ' in l)
        if b'/rgst' in head:
            inner = s.rp('decrypt', s.crypt, 0, body[0x1e0:]); s.note('pairing asked'); b'Np-AccountId: ' in inner or s.bad.append('account id unreadable')
            m = s.rp('encrypt', s.crypt, 0, b'AP-Ssid: x\r\nPS4-Mac: aabbccddeeff\r\nPS4-Nickname: PS4-prueba\r\nPS4-RegistKey: ' + REGKEY.hex().encode() + b'\r\nRP-KeyType: 2\r\nRP-Key: ' + MORNING.hex().encode() + b'\r\n')
            f['inp'] += ok + b'Content-Length: %d\r\n\r\n' % len(m) + m
        elif b'/sess/init' in head:
            s.note('session asked'); hdr[b'RP-Registkey'] == REGKEY.hex().encode() or s.bad.append('wrong regist key')
            b'/sie/ps4/' in head or s.bad.append('asked as another console'); f['inp'] += ok + b'Connection: close\r\nContent-Length: 0\r\nRP-Nonce: ' + base64.b64encode(s.nonce) + b'\r\n\r\n'
        elif b'/sess/ctrl' in head:
            s.auth = s.x.alloc(256); s.x.call('chiaki_rpcrypt_init_auth', s.auth, 1000, s.mem(s.nonce), s.mem(MORNING))
            s.rp('encrypt', s.auth, 0, REGKEY + bytes(8)) == base64.b64decode(hdr[b'RP-Auth']) or s.bad.append('wrong proof of pairing')
            s.note('control channel'); f['ctrl'] = True; f['rx'] = 0
            stype = s.rp('encrypt', s.auth, 0, bytes(16)); s.c = f; s.txn = 1
            f['inp'] += ok + b'Connection: keep-alive\r\nContent-Length: 0\r\nRP-Server-Type: ' + base64.b64encode(stype) + b'\r\n\r\n'
            s.box.at(0.2, lambda: s.say(0x33, b'\x4a' + b'abcdefghijklmnopqrstuvwxyz012345')); s.box.at(3, lambda: s.say(0xfe, b''))
    def say(s, typ, pl):
        if pl: pl = s.rp('encrypt', s.auth, s.txn, pl); s.txn += 1
        s.c['inp'] += struct.pack('>IHH', len(pl), typ, 0) + pl
    def ctrl(s, f):
        while len(f['out']) >= 8:
            n, typ, _ = struct.unpack('>IHH', f['out'][:8])
            if len(f['out']) < 8 + n: return
            f['out'] = f['out'][8 + n:]; s.note('control message %#x' % typ)
    def udp(s, f, port, d):
        if port == 9295: f['q'] += [b'RES2\0'] if d.startswith(b'SRC2') else []; return
        k = f.setdefault("id", len(s.streams) + 1)
        if k not in s.streams: s.streams[k] = Stream(s, f, port)
        s.streams[k].got(d)

class Stream:
    """Takion: port 9296 is the game, 9297 the line test before it."""
    def __init__(s, ps4, f, port): s.p = ps4; s.f = f; s.port = port; s.seq = s.tag = 0x1234567; s.gk_in = s.gk_out = None; s.kp = 0; s.part = b''; s.ids = [0, 0]; s.playing = False; s.states = []; s.hist = []; s.rx = 0; s.want = None; s.early = {}; s.mine = {}; s.idr = True; s.idrs = 0; s.told = []
    def ctl(s, chunk, pl, flags=0):
        b = bytes([0]) + struct.pack('>IIIBBH', s.ctag, 0, s.key(len(pl)), chunk, flags, len(pl) + 4) + pl; s.out(b)
    def key(s, n):
        if not s.gk_out: return 0
        k = s.kp; s.kp += (n + 15 & ~15) + 16; return k
    def out(s, b, kp=None):
        if s.gk_out:
            kp = struct.unpack('>I', b[9:13])[0] if kp is None else kp; p = s.p.mem(b); m = s.p.x.alloc(16)
            assert s.p.x.call('chiaki_takion_packet_mac', s.gk_out, p, len(b), 0, kp >> 32, kp, m, 0) == 0; b = bytes(s.p.x.u.mem_read(p, len(b)))
        if s.p.net.rnd.random() >= s.p.net.loss: s.f['q'].append(b)
    def data(s, msg, typ=0):  # repeated until acknowledged
        n = s.seq; s.seq += 1; s.mine[n] = 0
        def again():
            if n not in s.mine or (s.playing is None): return
            s.mine[n] += 1; s.ctl(0, struct.pack('>IHHB', n, 1, 0, typ) + msg, 1)
            if s.mine[n] < 40: s.p.box.at(0.25, again)
        again()
    def got(s, d):
        t = d[0] & 15; s.rx += 1; x = s.p.x
        if s.port == 9297 and not s.p.senkusha: return
        if s.port == 9297 and t == 3: s.p.box.at(0.004, lambda: s.f['q'].append(d)); return  # pings come back as they went
        if s.gk_in and t in (0, 5):
            kp = struct.unpack('>I', d[9:13] if t == 0 else d[11:15])[0]; p = s.p.mem(d); m, o = x.alloc(16), x.alloc(16)
            x.call('chiaki_takion_packet_mac', s.gk_in, p, len(d), 0, 0, kp, m, o)
            if x.u.mem_read(m, 4) != x.u.mem_read(o, 4): s.p.bad.append('wrong signature, packet type %d' % t)
        if t in (1, 6) and s.gk_in:
            kp = struct.unpack('>I', d[4:8])[0]; z = d[:8] + bytes(4) + d[12:]; p = s.p.mem(z); m = x.alloc(16); x.call('chiaki_gkcrypt_gmac', s.gk_in, 0, 0, kp, p, len(z), m)
            if bytes(x.u.mem_read(m, 4)) != d[8:12]: s.p.bad.append('wrong signature in the controller data')
            x.call('chiaki_gkcrypt_decrypt', s.gk_in, 0, 0, kp + 16, p + 12, len(d) - 12); (s.states if t == 6 else s.hist).append(bytes(x.u.mem_read(p + 12, len(d) - 12)))
        if t: return
        chunk, flags = d[13], d[14]; pl = d[17:]
        if chunk == 1: s.ctag = struct.unpack('>I', pl[:4])[0]; s.ctl(2, struct.pack('>IIHHI', s.tag, 0x19000, 0x64, 0x64, s.seq) + bytes(range(32)))
        elif chunk == 10: pl == bytes(range(32)) or s.p.bad.append('cookie'); s.ctl(11, b'')
        elif chunk == 3:
            n = struct.unpack('>I', pl[:4])[0]
            for k in [k for k in s.mine if k <= n]: del s.mine[k]
        elif chunk == 0:  # strictly in order, like SCTP: what comes after a gap waits for it
            n = struct.unpack('>I', pl[:4])[0]
            if s.want is None: s.want = n
            if n >= s.want: s.early[n] = (flags, pl)
            ready = []
            while s.want in s.early: ready.append(s.early.pop(s.want)); s.want = s.want + 1 & 0xffffffff
            gaps = sorted(s.early)[:4]
            s.ctl(3, struct.pack('>IIHH', s.want - 1 & 0xffffffff, 0x19000, len(gaps), 0) + b''.join(struct.pack('>HH', g - s.want + 1, g - s.want + 1) for g in gaps))
            for fl, q in ready:
                s.part += q[8:] if s.part else q[9:]
                if fl & 1: m, s.part = s.part, b''; s.msg(unpb(m), m)
    def msg(s, m, whole):
        k = m.get(1)
        if s.port == 9297: return s.line(m, k)
        if k == 0:
            big = unpb(m[2]); spec = base64.b64decode(big[3].rstrip(b'\0')); ks = s.p.rp('encrypt', s.p.auth, 0, bytes(len(spec))); js = bytes(a ^ b for a, b in zip(spec, ks))
            s.p.spec = js.rstrip(b'\0').decode(); hk = base64.b64decode(s.p.spec.split('"handshakeKey":"')[1].split('"')[0]); s.p.note('stream asked: ' + s.p.spec.split('"resolution":')[1][:60])
            H.new(hk, big[5], hashlib.sha256).digest() == big[6] or s.p.bad.append('wrong key signature'); W = (int.from_bytes(big[5][1:33], 'big'), int.from_bytes(big[5][33:65], 'big'))
            d = int.from_bytes(os.urandom(31), 'big'); pub = raw(mul(d, G)); sec = mul(d, W)[0].to_bytes(32, 'big')
            s.data(pb((1, 1), (3, pb((1, 1), (2, 1), (3, 1), (4, 1), (5, big[2]), (8, pub), (9, H.new(hk, pub, hashlib.sha256).digest())))))
            g = [s.p.x.alloc(4096), s.p.x.alloc(4096)]
            for q, i in zip(g, (3, 2)): assert s.p.x.call('chiaki_gkcrypt_init', q, 0, 0, i, s.p.mem(hk), s.p.mem(sec)) == 0
            s.gk_out, s.gk_in = g
            asked = json.loads(s.p.spec)['streamResolutions'][0]['resolution']; w, h = s.p.size or (asked['width'], asked['height']); s.p.header = SPS if (w, h) == (1920, 1080) else sps(w, h)
            s.p.box.at(0.05, lambda: s.data(pb((1, 13), (15, pb((1, pb((1, w), (2, h), (3, s.p.header))), (2, bytes([2, 16]) + struct.pack('>III', 48000, 480, 1)))))))
        elif k == 14: s.p.note('stream accepted'); s.playing = True; s.n = 0; s.p.box.at(0.05, s.tick)
        elif k == 8: s.p.note('client says goodbye'); s.playing = None
        elif k in (5, 25):
            s.told.append(k)
            if k == 25: s.idr = True; s.idrs += 1
    def tick(s):
        if not s.playing: return
        s.n += 1; n = s.n; nal = IDR if s.idr else PFR; s.idr = False; s.frame(n, nal + bytes([n & 127 | 128]) * 900)
        for j in range(3): s.av(3, (n - 1) * 3 + j + 1, 0, 1, 1 | 3 << 8, b'\xf4\xff\xfe')
        s.p.box.at(1 / 30, s.tick)
    def frame(s, n, nal):
        half = len(nal) // 2 + 1; a, b = nal[:half], nal[half:]; s.last = nal
        ok = all(s.av(2, n, i, 3, 1, struct.pack('>H', half - len(u)) + u) for i, u in enumerate((a, b)))
        if ok: s.av(2, n, 2, 3, 1, bytes(half + 2))  # not real recovery data: with a part missing the frame is lost
    def av(s, t, frame, unit, total, low, data):
        v = t == 2; s.ids[v] += 1; kp = s.key(len(data)); p = s.p.mem(data); s.p.x.call('chiaki_gkcrypt_decrypt', s.gk_out, 0, 0, kp + 16, p, len(data)); enc = bytes(s.p.x.u.mem_read(p, len(data)))
        dw = unit << 21 | total - 1 << 10 | low if v else unit << 24 | total - 1 << 16 | low
        before = len(s.f['q']); s.out(bytes([t]) + struct.pack('>HHIBII', s.ids[v] - 1 & 0xffff, frame, dw, 1 if v else 5, 0, kp) + (struct.pack('>BHB', 0, 0, 0) if False else (b'\0' * 3 if v else b'\0')) + enc, kp); return len(s.f['q']) > before
    def line(s, m, k):
        if k == 31: s.data(pb((1, 32), (32, pb((1, 9)))))
        elif k == 0: s.data(pb((1, 1), (3, pb((1, 1), (2, 1), (3, 1), (4, 1), (5, b'x')))))
        elif k == 8: s.p.note('line test over')
        elif k == 12:
            c = unpb(m[14])
            if c.get(1, 0) == 1:
                q = unpb(c[3]); d = bytes([2]) + struct.pack('>HHIB', 0, q[1], 0, 0xff); s.p.box.at(0.002, lambda: s.f['q'].append(d + bytes(q[2] - 28 - len(d))))
            elif c.get(1) == 4:
                q = unpb(c[5])
                if q[3]: s.data(pb((1, 12), (14, pb((1, 4), (5, pb((1, q[1]), (2, q[2]), (3, 1), (4, q[2])))))))
