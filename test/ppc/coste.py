#!/usr/bin/env python3
"""How much work the CPU has per stream packet (instructions, not time).   usage: coste.py <chiaki.elf>"""
import sys
from emu import *
e = Emu(sys.argv[1]); n = [0]
e.u.hook_add(UC_HOOK_BLOCK, lambda u, a, size, _: n.__setitem__(0, n[0] + size // 4))
g, k, s = e.alloc(4096), e.alloc(16), e.alloc(32); assert e.call('chiaki_gkcrypt_init', g, 0, 0, 3, k, s) == 0
SZ = 1400; p, m = e.alloc(2048), e.alloc(16); tot = 0
def cost(f, *a): n[0] = 0; e.call(f, *a); return n[0]
pos = 0; mac = dec = 0; N = 40
for i in range(N):
    e.u.mem_write(p, b'\x02' + bytes(SZ - 1)); mac += cost('chiaki_takion_packet_mac', g, p, SZ, 0, 0, pos, m, 0); dec += cost('chiaki_gkcrypt_decrypt', g, 0, 0, pos + 16, p, SZ); pos += SZ + 16 & ~15
mac //= N; dec //= N
for kbps in (5000, 8000, 15000):
    pk = kbps * 1000 / 8 / SZ; print('%5d kbps: %4d packets/s, signature %d + decrypt %d instructions each -> %.0f million/s (a core does ~1243 million cycles/s)' % (kbps, pk, mac, dec, pk * (mac + dec) / 1e6))
