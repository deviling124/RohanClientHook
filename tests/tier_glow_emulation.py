"""Runs the reference client's weapon glow code with the built novaclient.dll patches in an emulator.

TierGlow::Attach() and its stub are the compiled ones (found through the linker map); the client functions around them are
faked. Checks which glow subtype each equip path hands to the effect lookup. Not an in-game test.

Usage: python tests/tier_glow_emulation.py <novaclient.dll> <novaclient.map> [<rohanclient_unpacked.exe>]
"""
import re
import struct
import sys

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import *

dll_path, map_path = sys.argv[1], sys.argv[2]
exe_path = sys.argv[3] if len(sys.argv) > 3 else '00_reference/rohanclient_unpacked.exe'

uc = Uc(UC_ARCH_X86, UC_MODE_32)
mapped = {}


def need(address, size=0x1000):
    for page in range(address & ~0xFFF, (address + size + 0xFFF) & ~0xFFF, 0x1000):
        if page not in mapped:
            uc.mem_map(page, 0x1000)
            mapped[page] = True


def load(path):
    pe = pefile.PE(path)
    image = pe.get_memory_mapped_image()
    base = pe.OPTIONAL_HEADER.ImageBase
    need(base, len(image))
    uc.mem_write(base, image)
    return pe, base


need(0)             # fs:[0], the exception chain the compiled code touches
load(exe_path)
dll, dll_base = load(dll_path)


def symbol(pattern):
    for line in open(map_path, errors='replace'):
        if re.search(pattern, line):
            return int(line.split()[2], 16)
    raise SystemExit('symbol not in the map: ' + pattern)


attach = symbol(r'\?Attach@TierGlow@@')
report = symbol(r'\?Report@.*TierGlow@@')

STACK, HEAP, FAKE, END = 0x20000000, 0x30000000, 0x40000000, 0x50000000
for region in (STACK, HEAP, FAKE, END):
    need(region, 0x10000)
SELF, OTHER = HEAP + 0x1000, HEAP + 0x2000
MAIN, OFF = HEAP + 0x3000, HEAP + 0x4000
items = {}          # item object -> {option: value}
equipped = {}       # (character's inventory, slot) -> item
lookups = []        # glow subtypes handed to the effect lookup 0xB46730


def reg(name):
    return uc.reg_read(name)


def arg(index):
    return struct.unpack('<I', uc.mem_read(reg(UC_X86_REG_ESP) + 4 + 4 * index, 4))[0]


def leave(result, pop=0):
    esp = reg(UC_X86_REG_ESP)
    back = struct.unpack('<I', uc.mem_read(esp, 4))[0]
    uc.reg_write(UC_X86_REG_EAX, result & 0xFFFFFFFF)
    uc.reg_write(UC_X86_REG_ESP, esp + 4 + pop)
    uc.reg_write(UC_X86_REG_EIP, back)


def lookup():
    lookups.append(arg(1))
    uc.mem_write(arg(2), struct.pack('<i', -1))     # no effect found: nothing is created
    leave(0, 12)


fakes = {
    0xACCDB0: lambda: leave(items[reg(UC_X86_REG_ECX)].get(arg(0), 0), 4),                   # item option
    0xACCE90: lambda: leave(items[reg(UC_X86_REG_ECX)]['type'], 4),                          # weapon type
    0xAD05D0: lambda: leave(equipped.get((reg(UC_X86_REG_ECX), arg(1)), 0), 8),              # equipped item
    0xB46730: lookup,
    0xB85340: lambda: leave(0, 4),                                                           # option flag 0x3B: off
    0xB47BC0: lambda: leave(0),
    0xB48850: lambda: leave(0),
    0xB8DA6E: lambda: leave(reg(UC_X86_REG_EAX)),                                            # stack cookie check
    report: lambda: leave(0),
}
# The Windows functions Attach() calls, through the DLL's import table.
imports = {b'VirtualProtect': (1, 16), b'FlushInstructionCache': (1, 12), b'GetCurrentProcess': (0xFFFFFFFF, 0)}
slot = FAKE
for entry in dll.DIRECTORY_ENTRY_IMPORT:
    for item in entry.imports:
        if item.name in imports:
            result, pop = imports[item.name]
            uc.mem_write(item.address, struct.pack('<I', slot))
            fakes[slot] = lambda r=result, p=pop: leave(r, p)
            slot += 16


def hook(_uc, address, _size, _user):
    if address in fakes:
        fakes[address]()


uc.hook_add(UC_HOOK_CODE, hook)


def run(function, *args):
    esp = STACK + 0xF000
    for value in reversed(args):
        esp -= 4
        uc.mem_write(esp, struct.pack('<I', value & 0xFFFFFFFF))
    esp -= 4
    uc.mem_write(esp, struct.pack('<I', END))
    uc.reg_write(UC_X86_REG_ESP, esp)
    uc.emu_start(function, END, count=100000)
    assert reg(UC_X86_REG_EIP) == END, 'did not return from %x' % function
    return reg(UC_X86_REG_EAX)


def put(address, value):
    need(address, 4)
    uc.mem_write(address, struct.pack('<I', value))


put(0xD3FFC0, SELF)
for pointer in (0xD83918, 0xD7CC98):
    put(pointer, HEAP + 0x100)
need(0xD35E90, 4)
for character in (SELF, OTHER):
    put(character + 0x5B4, character + 0x600)
    put(character + 0x110, 0)
    put(character + 4, 0)

stock = bytes(uc.mem_read(0x8432B8, 8))
run(attach)
assert bytes(uc.mem_read(0x8432B8, 1)) == b'\xE9' and stock != bytes(uc.mem_read(0x8432B8, 8)), 'Attach did not patch'
for site in (0x843602, 0x845000, 0x844E8F):
    assert bytes(uc.mem_read(site, 2)) == b'\x90\x90', 'jump at %x still there' % site

# Subtype of (step) for a single weapon and its off-hand "divide" twin, from the client's tables.
SINGLE = {0: 0, 3: 0xA5, 9: 0x9F, 6: 0xA2}
STEP = {0: 0, 1: 3, 2: 9, 3: 6, 4: 0, -1: 0}
failures = 0
cases = 0


def check(what, got, expected):
    global failures, cases
    cases += 1
    if got != expected:
        failures += 1
        print('FAIL', what, 'got', got, 'expected', expected)


for who, character in (('own', SELF), ('other', OTHER)):
    for refine_option in (None, 0x4F, 0x55):
        for refine in ((0,) if refine_option is None else (1, 5, 9, 10, 20)):
            for tier in (0, 1, 2, 3, 4, -1):
                options = {'type': 2, 69: tier}
                if refine_option:
                    options[refine_option] = refine
                items[MAIN], items[OFF] = dict(options), dict(options)
                equipped.clear()
                equipped[(character + 0x600, 5)] = MAIN
                equipped[(character + 0x600, 6)] = OFF
                expected = SINGLE[STEP[tier]]
                label = '%s tier=%d refine=%s:%d' % (who, tier, refine_option, refine)
                for hand in (-1, 5, 6):
                    check(label + ' selector hand %d' % hand, run(0x843290, character, MAIN, hand), expected)
                lookups.clear()
                run(0x844DB0, character)                                    # equip refresh: main hand, then off hand
                check(label + ' refresh main+off', lookups, [expected, expected])
                lookups.clear()
                run(0x844FA0, character, MAIN, 5)
                check(label + ' item path 0x844fa0', lookups, [expected])
                lookups.clear()
                run(0x8435A0, character, MAIN, 5)                           # returns before the lookup when there is no glow
                check(label + ' item path 0x8435a0', lookups, [expected] if expected else [])

print('%d of %d checks failed' % (failures, cases) if failures else 'tier glow emulation: %d checks passed' % cases)
sys.exit(1 if failures else 0)
