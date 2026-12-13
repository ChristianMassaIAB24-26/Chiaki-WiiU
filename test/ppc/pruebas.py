#!/usr/bin/env python3
"""usage: pruebas.py <chiaki.elf>"""
import sys, struct
from emu import *
elf = sys.argv[1]; bad = 0
NOT_HERE = {
    'gkcrypt/ecdh': "imposes a fixed key, which Chiaki cannot do with mbedTLS; vincular.py checks the exchange",
    'fec/fec': 'takes parameters; vincular.py runs all its cases', 'takion/send_buffer': 'needs threads; app.py uses it'}
def say(ok, what):
    global bad
    bad += not ok; print('ok  ' if ok else 'FAIL', what, flush=True)

# --- random numbers and key exchange
e = Emu(elf); b = e.alloc(32)
try:
    r1 = e.call('chiaki_random_bytes_crypt', b, 16); v1 = bytes(e.u.mem_read(b, 16))
    r2 = e.call('chiaki_random_bytes_crypt', b, 16); v2 = bytes(e.u.mem_read(b, 16))
    say(r1 == 0 and r2 == 0 and v1 != v2 and any(v1), 'chiaki_random_bytes_crypt -> %d, %d' % (r1, r2))
    if 'chiaki_ecdh_init' in e.sym:
        x, y = e.alloc(4096), e.alloc(4096)
        say(e.call('chiaki_ecdh_init', x) == 0 and e.call('chiaki_ecdh_init', y) == 0, 'chiaki_ecdh_init')
        hk = e.alloc(16); out = []
        for k in (x, y):
            key, ks, sig, ss = e.alloc(128), e.alloc(4), e.alloc(64), e.alloc(4); e.w32(ks, 128); e.w32(ss, 64)
            assert e.call('chiaki_ecdh_get_local_pub_key', k, key, ks, hk, sig, ss) == 0; out.append((key, e.r32(ks), sig, e.r32(ss)))
        s1, s2 = e.alloc(64), e.alloc(64)
        a1 = e.call('chiaki_ecdh_derive_secret', x, s1, out[1][0], out[1][1], hk, out[1][2], out[1][3])
        a2 = e.call('chiaki_ecdh_derive_secret', y, s2, out[0][0], out[0][1], hk, out[0][2], out[0][3])
        say(a1 == a2 == 0 and e.u.mem_read(s1, 32) == e.u.mem_read(s2, 32), 'both sides derive the same secret')
except (Stop, UcError) as x: say(False, 'random/ecdh: %r at %x' % (x, e.u.reg_read(UC_PPC_REG_PC)))
print('   not simulated:', e.unknown or '-')

# --- Chiaki's own unit tests (known answers), big-endian
for suite in ('seq_num', 'key_state', 'feedback', 'reorder_queue', 'rpcrypt', 'gkcrypt', 'fec', 'regist', 'bitstream', 'takion'):
    e = Emu(elf); t = e.sym.get('tests_' + suite)
    if not t: print('--   no suite', suite); continue
    while e.r32(t):
        name, fn, setup, td, opt, par = (e.r32(t + 4 * i) for i in range(6)); t += 24; n = e.rs(name)
        if n == '/send_after_receive_error': continue
        if suite + n in NOT_HERE: print('--  ', suite + n, '(%s)' % NOT_HERE[suite + n]); continue
        try:
            user = e.call(setup, 0, 0) if setup else 0
            r = e.call(fn, 0, user, limit=120); say(r == 0, '%s%s%s' % (suite, n, '' if r == 0 else ' -> %d %s' % (r, e.out[-3:])))
        except (Stop, UcError) as x: say(False, '%s%s: %s at %x %s' % (suite, n, x, e.u.reg_read(UC_PPC_REG_PC), e.out[-3:])); e = Emu(elf)
    if e.unknown: print('   not simulated:', e.unknown)
print('failed:', bad); sys.exit(bad != 0)
