#!/usr/bin/env python3
"""Runs the real Wii U executable's PowerPC code on a computer (CPU only: Unicorn; the system is simulated here).
   usage: emu.py <chiaki.elf> [no-entropy-elf]"""
import os, struct, sys, time, socket
from unicorn import *
from unicorn.ppc_const import *
from elftools.elf.elffile import ELFFile

R = lambda n: UC_PPC_REG_0 + n
HEAP, HEAP_SZ, STACK, STOP = 0x20000000, 0xe000000, 0x30100000, 0x3F000000

class Stop(Exception): pass

class Emu:
    def __init__(s, path, verbose=False):
        s.verbose = verbose; s.out = []; s.net = None; s.t = 10**9; s.spec = {}; s.unknown = set()
        e = ELFFile(open(path, 'rb')); st = e.get_section_by_name('.symtab')
        s.sym = {}; s.imp = {}
        for y in st.iter_symbols():
            if not y.name: continue
            s.sym.setdefault(y.name, y['st_value'])
            if 0xc0000000 <= y['st_value'] < 0xc0001000: s.imp[y['st_value']] = y.name
        u = s.u = Uc(UC_ARCH_PPC, UC_MODE_PPC32 | UC_MODE_BIG_ENDIAN)
        u.mem_map(0x02000000, 0x400000); u.mem_map(0x10000000, 0x400000); u.mem_map(0xc0000000, 0x1000)
        u.mem_map(HEAP, HEAP_SZ); u.mem_map(STACK - 0x100000, 0x110000); u.mem_map(STOP & ~0xffff, 0x10000)
        for sec in e.iter_sections():
            a = sec['sh_addr']
            if a and sec['sh_type'] != 'SHT_NOBITS' and sec['sh_size'] and not sec.name.startswith('.rela'): u.mem_write(a, sec.data())
        s.brk = HEAP
        # imported data: pointers to functions of the default heap
        for n in ('MEMAllocFromDefaultHeap', 'MEMAllocFromDefaultHeapEx', 'MEMFreeToDefaultHeap'):
            if n in s.sym:
                f = 0xc0000f00 + 8 * len([k for k in s.imp.values() if k.startswith('*')]); s.imp[f] = '*' + n
                s.w32(s.sym[n], f)
        u.reg_write(UC_PPC_REG_MSR, u.reg_read(UC_PPC_REG_MSR) | 0x2000)
        u.hook_add(UC_HOOK_CODE, s.on_import, begin=0xc0000000, end=0xc0000fff)
        s.sizes = {}
        def mal(al, n): q = s.alloc(n, al); s.sizes[q] = n; return q
        def rea(q, n):
            p2 = mal(64, n)
            if q: u.mem_write(p2, bytes(u.mem_read(q, min(n, s.sizes.get(q, n)))))
            return p2
        def cal(n): q = mal(64, n); u.mem_write(q, b'\0' * n); return q
        def msz(e, a): return 0
        for name, fn in (('malloc', lambda e, a: mal(64, a(0))), ('_malloc_r', lambda e, a: mal(64, a(1))), ('free', lambda e, a: 0), ('_free_r', lambda e, a: 0),
                         ('calloc', lambda e, a: cal(a(0) * a(1))), ('_calloc_r', lambda e, a: cal(a(1) * a(2))), ('realloc', lambda e, a: rea(a(0), a(1))),
                         ('_realloc_r', lambda e, a: rea(a(1), a(2))), ('memalign', lambda e, a: mal(max(a(0), 64), a(1))), ('aligned_alloc', lambda e, a: mal(max(a(0), 64), a(1))),
                         ('_memalign_r', lambda e, a: mal(max(a(1), 64), a(2)))):
            if name in s.sym: s.hook(name, fn)
    def w32(s, a, v): s.u.mem_write(a, struct.pack('>I', v & 0xffffffff))
    def r32(s, a): return struct.unpack('>I', s.u.mem_read(a, 4))[0]
    def rs(s, a):
        b = b''
        while not b.endswith(b'\0'): b += bytes(s.u.mem_read(a, 1)); a += 1
        return b[:-1].decode(errors='replace')
    def alloc(s, n, al=0x40):
        s.brk = (s.brk + al - 1) & ~(al - 1); p = s.brk; s.brk += n + 16
        if s.brk > HEAP + HEAP_SZ: raise Stop('heap')
        return p
    def arg(s, i): return s.u.reg_read(R(3 + i))
    def ticks(s):
        s.t += 37 + os.urandom(1)[0]; return s.t
    def on_import(s, u, addr, size, _):
        n = s.imp.get(addr)
        if n is None: raise Stop('jump into %x' % addr)
        n = n.lstrip('*'); r = 0; a = s.arg
        if n == 'MEMAllocFromDefaultHeap': r = s.alloc(a(0))
        elif n == 'MEMAllocFromDefaultHeapEx': r = s.alloc(a(0), max(a(1) if a(1) < 0x80000000 else 0x40, 4))
        elif n in ('OSGetTime', 'OSGetSystemTime'):
            t = s.ticks(); u.reg_write(R(4), t & 0xffffffff); r = t >> 32
        elif n in ('htons', 'ntohs'): r = a(0) & 0xffff
        elif n in ('htonl', 'ntohl'): r = a(0)
        elif n == 'OSGetThreadSpecific': r = s.spec.get(('tls', a(0)), 0)
        elif n == 'OSSetThreadSpecific': s.spec[('tls', a(0))] = a(1)
        elif n == 'OSGetTick': r = s.ticks() & 0xffffffff
        elif n == 'OSSleepTicks': s.t += (a(0) << 32 | a(1)) + os.urandom(1)[0]
        elif n == 'OSGetSystemInfo':
            if 'si' not in s.spec:
                s.spec['si'] = s.alloc(64); s.w32(s.spec['si'], 248625000)
            r = s.spec['si']
        elif n == 'OSGetCurrentThread':
            s.spec.setdefault('th', s.alloc(0x800)); r = s.spec['th']
        elif n in ('OSFastMutex_TryLock', 'OSTryLockMutex', 'OSUninterruptibleSpinLock_Acquire', 'OSUninterruptibleSpinLock_Release'): r = 1
        elif n == 'memset': u.mem_write(a(0), bytes([a(1) & 255]) * a(2)); r = a(0)
        elif n in ('memcpy', 'memmove', 'OSBlockMove'):
            if a(2): u.mem_write(a(0), bytes(u.mem_read(a(1), a(2))))
            r = a(0)
        elif n == 'OSBlockSet': u.mem_write(a(0), bytes([a(1) & 255]) * a(2)); r = a(0)
        elif n in ('OSReport', 'OSConsoleWrite'): s.out.append(s.rs(a(0)))
        elif n in ('OSFatal', 'OSPanic', '_Exit', 'exit', 'abort'): raise Stop(n + ' ' + (s.rs(a(0)) if n == 'OSFatal' else ''))
        elif s.net and hasattr(s.net, 'on_' + n): r = getattr(s.net, 'on_' + n)(s, a)
        elif n not in ('OSInitMutex', 'OSLockMutex', 'OSUnlockMutex', 'OSFastMutex_Init', 'OSFastMutex_Lock', 'OSFastMutex_Unlock',
                       'OSInitSpinLock', 'MEMFreeToDefaultHeap', 'DCFlushRange', 'OSFastCond_Init', 'OSFastCond_Signal'): s.unknown.add(n)
        u.reg_write(R(3), r & 0xffffffff); u.reg_write(UC_PPC_REG_PC, u.reg_read(UC_PPC_REG_LR))
    def hook(s, name, fn):  # fn(emu, arg) -> value to return instead of running it, or None to go on
        def cb(u, addr, size, _):
            r = fn(s, s.arg)
            if r is not None: u.reg_write(R(3), r & 0xffffffff); u.reg_write(UC_PPC_REG_PC, u.reg_read(UC_PPC_REG_LR))
        a = s.sym[name]; s.u.hook_add(UC_HOOK_CODE, cb, begin=a, end=a)
    def call(s, f, *args, limit=0):
        f = s.sym[f] if isinstance(f, str) else f
        s.u.reg_write(R(1), STACK - 0x100); s.w32(STACK - 0x100, 0)
        for i, v in enumerate(args): s.u.reg_write(R(3 + i), v & 0xffffffff)
        s.u.reg_write(UC_PPC_REG_LR, STOP)
        s.u.emu_start(f, STOP, timeout=limit * 10**6)
        if s.u.reg_read(UC_PPC_REG_PC) != STOP: raise Stop('timeout at %x' % s.u.reg_read(UC_PPC_REG_PC))
        return s.u.reg_read(R(3))
