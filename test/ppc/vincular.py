#!/usr/bin/env python3
"""Full pairing with the real Wii U code against a made-up PS4 (nothing leaves this computer).
   usage: vincular.py <chiaki.elf>"""
import sys, struct, hashlib, hmac as H, os, base64
from emu import *
elf = sys.argv[1]; bad = 0
def say(ok, what):
    global bad
    bad += not ok; print('ok  ' if ok else 'FAIL', what, flush=True)
TICKS = 62156250
PIN, ACCOUNT = 12345678, bytes.fromhex('efcdab8967452301')

class Net:
    """nsysnet as seen by the app. loopback=False: what is sent to 127.0.0.1 is lost."""
    def __init__(s, loopback, reply): s.fd = {}; s.err = 0; s.n = 0; s.loop = loopback; s.reply = reply; s.port = 5000; s.log = []
    rcvbuf = 'ok'
    def fail(s, e): s.err = e; return -1
    def on___rplwrap_socketlasterr(s, e, a): return s.err
    def on___rplwrap_socket(s, e, a):
        s.n += 1; s.fd[s.n] = dict(tcp=a(1) == 1, q=[], nb=False, conn=None, out=b'', inp=b'', port=0); return s.n
    def on___rplwrap_socketclose(s, e, a): s.fd.pop(a(0), None); return 0
    def on___rplwrap_setsockopt(s, e, a):
        if a(2) == 0x1016: s.fd[a(0)]['nb'] = e.r32(a(3)) != 0
        if a(2) == 0x10000: return 0 if s.rcvbuf != 'none' else s.fail(11)
        if a(2) == 0x1002:  # a real Wii U answers "invalid argument" to the 102400 Chiaki asks for
            n = e.r32(a(3))
            if s.rcvbuf == 'none' or (s.rcvbuf == 'bound' and not s.fd[a(0)]['port']) or n & (n - 1): return s.fail(11)
            s.fd[a(0)]['rb'] = n
        return 0
    def on___rplwrap_getsockopt(s, e, a): e.w32(a(3), s.fd[a(0)]['nb'] if a(2) == 0x1016 else s.fd[a(0)].get('rb', 8192) if a(2) == 0x1002 else 0); return 0
    def on___rplwrap_bind(s, e, a): s.port += 1; s.fd[a(0)]['port'] = s.port; return 0
    def sa(s, e, p, ip, port): e.u.mem_write(p, struct.pack('>HH4s8x', 2, port, bytes(ip)))
    def on___rplwrap_getsockname(s, e, a): s.sa(e, a(1), (127, 0, 0, 1), s.fd[a(0)]['port']); return 0
    def on___rplwrap_getpeername(s, e, a):
        c = s.fd[a(0)]['conn']
        if not c: return s.fail(9)
        s.sa(e, a(1), *c); return 0
    def on___rplwrap_getaddrinfo(s, e, a):
        p, q = e.alloc(64), e.alloc(32); s.sa(e, q, [int(x) for x in e.rs(a(0)).split('.')], 0)
        e.u.mem_write(p, struct.pack('>iiiiIIII', 0, 2, 2, 17, 16, 0, q, 0)); e.w32(a(3), p); return 0
    def on___rplwrap_freeaddrinfo(s, e, a): return 0
    def on___rplwrap_connect(s, e, a):
        f = s.fd[a(0)]; _, port, ip = struct.unpack('>HH4s', e.u.mem_read(a(1), 8)); f['conn'] = (ip, port)
        s.log.append(('tcp' if f['tcp'] else 'udp', port))
        return s.fail(22) if f['tcp'] and f['nb'] else 0
    def on___rplwrap_send(s, e, a):
        f = s.fd[a(0)]; d = bytes(e.u.mem_read(a(1), a(2)))
        if f['tcp']:
            f['out'] += d; r = s.reply(f['out'])
            if r: f['inp'] += r
        else: s.log.append(d); f['q'] += [b'RES2\0'] if d.startswith(b'SRC2') else []
        return a(2)
    def on___rplwrap_sendto(s, e, a):
        _, port, ip = struct.unpack('>HH4s', e.u.mem_read(a(4), 8))
        if ip[0] == 127 and s.loop:
            for f in s.fd.values():
                if f['port'] == port: f['q'].append(bytes(e.u.mem_read(a(1), a(2))))
        return a(2)
    def on___rplwrap_recvfrom(s, e, a, addr=True):
        f = s.fd[a(0)]
        if a(1) & 2047: return s.fail(12)  # what the real console did to GreenU
        if not f['tcp']:
            if not f['q']: return s.fail(6)
            d = f['q'].pop(0)[:a(2)]
            if addr and a(4): s.sa(e, a(4), f['conn'][0] if f['conn'] else (127, 0, 0, 1), f['conn'][1] if f['conn'] else 0); e.w32(a(5), 16)
        else:
            if not f['inp']: return s.fail(6)
            d, f['inp'] = f['inp'][:a(2)], f['inp'][a(2):]
        e.u.mem_write(a(1), d); return len(d)
    def on___rplwrap_recv(s, e, a): return s.on___rplwrap_recvfrom(e, a, False)
    def on___rplwrap_select(s, e, a):
        n = 0
        for k, p in enumerate((a(1), a(2), a(3))):
            if not p: continue
            m, r = e.r32(p), 0
            for fd, f in s.fd.items():
                if m >> fd & 1 and ((k == 0 and (f['q'] or f['inp'])) or (k == 1 and f['tcp'])): r |= 1 << fd; n += 1
            e.w32(p, r)
        if not n and a(4): e.t += e.r32(a(4)) * TICKS + e.r32(a(4) + 4) * TICKS // 10**6
        return n
    def on_inet_ntop(s, e, a):
        d = '.'.join(map(str, e.u.mem_read(a(1), 4))).encode() + b'\0'; e.u.mem_write(a(2), d); return a(2)
    on___rplwrap_inet_ntop = on_inet_ntop

def machine(net):
    e = Emu(elf); e.net = net; e.logs = []
    cb = 0xc0000fc0; e.imp[cb] = '*applog'; net and setattr(net, 'on_applog', lambda e, a: e.logs.append(e.rs(a(1))) or 0)
    e.logp = e.alloc(16)
    for k, v in enumerate((0xff & ~0x10, cb, 0)): e.w32(e.logp + 4 * k, v)
    e.call('__init_wut_socket'); e.threads = []
    def thread(e, a): e.threads.append((a(1), a(2))); return 0
    e.hook('chiaki_thread_create', thread); return e

def pair(loopback):
    ps4 = Emu(elf); ps4.crypt = None; seen = {}
    def reply(data):
        if b'\r\n\r\n' not in data: return
        head, body = data.split(b'\r\n\r\n', 1)
        size = int([l for l in head.split(b'\r\n') if l.lower().startswith(b'content-length')][0].split(b':')[1])
        if len(body) < size: return
        seen['head'] = head; b = ps4.alloc(2048); ps4.u.mem_write(b, body[0x1e0:])
        ps4.call('chiaki_rpcrypt_decrypt', ps4.crypt, 0, 0, b, b, size - 0x1e0) if False else ps4.call('chiaki_rpcrypt_decrypt', ps4.crypt, 0, 0, 0, b, b, size - 0x1e0)
        seen['inner'] = bytes(ps4.u.mem_read(b, size - 0x1e0))
        msg = b'AP-Ssid: x\r\nPS4-Mac: 0123456789ab\r\nPS4-Nickname: PS4-prueba\r\nPS4-RegistKey: 3132333435363738\r\nRP-KeyType: 2\r\nRP-Key: 000102030405060708090a0b0c0d0e0f\r\n'
        ps4.u.mem_write(b, msg); ps4.call('chiaki_rpcrypt_encrypt', ps4.crypt, 0, 0, 0, b, b, len(msg))
        return b'HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: %d\r\n\r\n' % len(msg) + bytes(ps4.u.mem_read(b, len(msg)))
    net = Net(loopback, reply); e = machine(net)
    def keys(e, a):  # the PS4 works out the same keys from the PIN shown on its screen
        ps4.crypt = ps4.alloc(256); amb = ps4.alloc(16); ps4.u.mem_write(amb, bytes(e.u.mem_read(a(2), 16)))
        seen['pin'] = a(4); ps4.call('chiaki_rpcrypt_init_regist', ps4.crypt, a(1), amb, a(3), PIN)
    e.hook('chiaki_rpcrypt_init_regist', keys)
    regist, info, host = e.alloc(4096), e.alloc(256), e.alloc(32); e.u.mem_write(host, b'192.168.1.50\0')
    e.u.mem_write(info, struct.pack('>iII I8sIIII', 1000, host, 0, 0, ACCOUNT, PIN, 0, 0, 0))
    ev = {}; cbp = 0xc0000fc8; e.imp[cbp] = '*event'
    def event(e, a):
        ev['type'] = e.r32(a(0)); h = e.r32(a(0) + 4)
        if h: ev['host'] = bytes(e.u.mem_read(h, 512))
        return 0
    net.on_event = event
    try:
        r = e.call('chiaki_regist_start', regist, e.logp, info, cbp, 0)
        f, arg = e.threads.pop(0); e.call(f, arg, limit=60)
    except (Stop, UcError) as x:
        say(False, 'pairing: %s at %x' % (x, e.u.reg_read(UC_PPC_REG_PC))); print(*e.logs, sep='\n     '); return
    say(ev.get('type') == 2 or 'host' in ev, 'pairing finished well (event %s), loopback %s' % (ev.get('type'), loopback))
    say(b'Np-AccountId: ' + base64.b64encode(ACCOUNT) in seen.get('inner', b''), 'the PS4 can read the account id: %r' % seen.get('inner', b'')[-40:])
    h = ev.get('host', b''); say(b'12345678' in h and bytes(range(16)) in h and b'PS4-prueba' in h, 'keys and name received are the ones sent')
    if bad: print('    ', *e.logs, sep='\n     ')
    print('   network:', net.log, '| not simulated:', e.unknown or '-')

def main():
    for lb in (True, False): pair(lb)

    # stop without loopback: must be noticed at once, and a plain wait must last what it should
    for lb in (True, False):
        e = machine(Net(lb, None)); sp = e.alloc(64); e.call('chiaki_stop_pipe_init', sp)
        t = e.t; r = e.call('chiaki_stop_pipe_select_single', sp, -1, 0, 0, 0, 150); ms = (e.t - t) * 1000 / TICKS
        say(r == 10 or 140 <= ms <= 190, 'waiting 150 ms took %.0f (result %d)' % (ms, r)); tmo = r
        e.call('chiaki_stop_pipe_stop', sp); t = e.t; r = e.call('chiaki_stop_pipe_select_single', sp, -1, 0, 0, 0, 2000)
        say(r != tmo and (e.t - t) * 1000 / TICKS < 50, 'stopping is noticed at once, loopback %s (result %d)' % (lb, r))
        e.call('chiaki_stop_pipe_reset', sp); r = e.call('chiaki_stop_pipe_select_single', sp, -1, 0, 0, 0, 40)
        say(r == tmo, 'after a reset it waits again')

    # key exchange against an independent implementation (secp256k1 in Python)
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
    e = Emu(elf); x = e.alloc(4096); e.call('chiaki_ecdh_init', x); hk = os.urandom(16); hp = e.alloc(16); e.u.mem_write(hp, hk)
    k, ks, sg, ss = e.alloc(128), e.alloc(4), e.alloc(64), e.alloc(4); e.w32(ks, 128); e.w32(ss, 64)
    e.call('chiaki_ecdh_get_local_pub_key', x, k, ks, hp, sg, ss); pub = bytes(e.u.mem_read(k, e.r32(ks)))
    W = (int.from_bytes(pub[1:33], 'big'), int.from_bytes(pub[33:65], 'big')); d = int.from_bytes(os.urandom(31), 'big')
    say((W[1] ** 2 - W[0] ** 3 - 7) % P == 0 and bytes(e.u.mem_read(sg, 32)) == H.new(hk, pub, hashlib.sha256).digest(), 'public key and its signature are valid')
    mine = raw(mul(d, G)); e.u.mem_write(k, mine); out = e.alloc(64); r = e.call('chiaki_ecdh_derive_secret', x, out, k, 65, hp, sg, 32)
    say(r == 0 and bytes(e.u.mem_read(out, 32)) == mul(d, W)[0].to_bytes(32, 'big'), 'shared secret matches an independent implementation')

    # error correction, all of Chiaki's cases
    e = Emu(elf); t = e.sym['tests_fec']; fn = e.r32(t + 4); ids = e.r32(e.r32(t + 20) + 4); n = ok = 0
    while e.r32(ids + 4 * n):
        pr = e.alloc(16); e.w32(pr, 0); e.w32(pr + 4, e.r32(ids + 4 * n))
        try: ok += e.call(fn, pr, 0, limit=60) == 0
        except (Stop, UcError) as x: print('   fec case', n, x, e.unknown); break
        n += 1
    say(n and ok == n, 'error correction: %d of %d cases' % (ok, n))

if __name__ == '__main__':
    main()
    print('failed:', bad); sys.exit(bad != 0)
