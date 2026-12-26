#!/usr/bin/env python3
"""The screen program for the unit, build/pkg/SensusLichess.exe, in an ARM emulator: start, the unit's messages, the tile. Needs unicorn and pefile."""
import os
import struct
import subprocess
import sys

from unicorn import Uc, UcError, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_THUMB
from unicorn.arm_const import *

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if len(sys.argv) < 2:
    ps = [(c, subprocess.Popen([sys.executable, os.path.abspath(__file__)] + c, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)) for c in (["A9"], ["A15"], ["A9", "noqml"])]
    bad = 0
    for c, p in ps:
        text = p.communicate(timeout=100)[0]
        print("== %s\n%s" % (" ".join(c), text)); bad += p.returncode != 0
    sys.exit("FAILED: %d of %d" % (bad, len(ps)) if bad else 0)
CPU, NOQML = sys.argv[1], "noqml" in sys.argv
APP = "\\HDD3\\Qt\\0x000000d9\\app\\"
STUBS, HEAP, HEAP_SIZE, STACKS, BACK = 0x70000000, 0x20000000, 0x01000000, 0x60000000, 0x700FFF00
R = [UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3]

uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
uc.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_A9 if CPU == "A9" else UC_CPU_ARM_CORTEX_A15)
uc.reg_write(UC_ARM_REG_C1_C0_2, uc.reg_read(UC_ARM_REG_C1_C0_2) | (0xF << 20))      # the floating-point unit has to be switched on by hand
uc.reg_write(UC_ARM_REG_FPEXC, 0x40000000)
u32 = lambda a: struct.unpack("<I", uc.mem_read(a, 4))[0]
i32 = lambda a: struct.unpack("<i", uc.mem_read(a, 4))[0]
w32 = lambda a, *v: uc.mem_write(a, struct.pack("<%dI" % len(v), *[x & 0xFFFFFFFF for x in v]))
uc.mem_map(HEAP, HEAP_SIZE); uc.mem_map(STUBS, 0x100000); uc.mem_map(STACKS, 0x400000)
heap_at = HEAP


def cstr(a):
    b = b""
    while b"\0" not in b: b += bytes(uc.mem_read(a + len(b), 16))
    return b[:b.index(b"\0")].decode("latin-1")


def wstr(a, n=None):
    out = ""
    while n is None or len(out) < n:
        c = struct.unpack("<H", uc.mem_read(a + 2 * len(out), 2))[0]
        if n is None and not c: break
        out += chr(c)
    return out


def alloc(n):
    global heap_at
    a, heap_at = heap_at, heap_at + max(8, (n + 7) & ~7)
    return a


def text(s):
    a = alloc(2 * len(s) + 2); uc.mem_write(a, s.encode("utf-16le") + b"\0\0"); return a


# ---- the program, put into memory as the loader does it ----
exe = open(os.path.join(HERE, "build", "pkg", "SensusLichess.exe"), "rb").read()
pe = struct.unpack_from("<I", exe, 0x3C)[0]
opt = pe + 24
entry, base = struct.unpack_from("<I", exe, opt + 16)[0], struct.unpack_from("<I", exe, opt + 28)[0]
uc.mem_map(base, (struct.unpack_from("<I", exe, opt + 56)[0] + 0xFFF) & ~0xFFF)
for i in range(struct.unpack_from("<H", exe, pe + 6)[0]):
    vs, va, rs, ro = struct.unpack_from("<4I", exe, opt + struct.unpack_from("<H", exe, pe + 20)[0] + 40 * i + 8)
    uc.mem_write(base + va, exe[ro:ro + min(rs, vs)])
names, by_name, dlls = [], {}, []


def stub(name):
    if name not in by_name:
        by_name[name] = STUBS + 4 * len(names)
        uc.mem_write(by_name[name], b"\x70\x47\x00\xbf")      # bx lr
        names.append(name)
    return by_name[name] | 1


o = base + struct.unpack_from("<I", exe, opt + 104)[0]
while u32(o + 12):
    dlls.append(cstr(base + u32(o + 12)))
    ilt, iat, k = base + (u32(o) or u32(o + 16)), base + u32(o + 16), 0
    while u32(ilt + 4 * k):
        n = cstr(base + u32(ilt + 4 * k) + 2)
        w32(iat + 4 * k, alloc(32) if n.startswith("?staticMetaObject") else stub(n)); k += 1
    o += 20

now, log, props, links, timers, told, written, unknown, sources, fails, order = 1000, [], {}, {}, {}, [], [], set(), [], [], []
maps = {}
layout, stopped, tile = (8, 320, 748, 576, 8, 499, 3), None, None


def arg(i):
    return uc.reg_read(R[i]) if i < 4 else u32(uc.reg_read(UC_ARM_REG_SP) + 4 * (i - 4))


def on_call(_uc, at, _size, _):
    global stopped, tile
    n = names[(at - STUBS) // 4]
    r = 0
    if n == "LocalAlloc": r = alloc(arg(1))
    elif n == "GetTickCount": r = now
    elif n == "OutputDebugStringW": log.append(wstr(arg(0)).rstrip())
    elif n == "GetModuleFileNameW":
        t = APP + "SensusLichess.exe"; uc.mem_write(arg(1), t.encode("utf-16le") + b"\0\0"); r = len(t)
    elif n == "CreateFileW":
        if arg(1) & 0x40000000: written.append(wstr(arg(0)))
        r = 100
    elif n in ("CreateDirectoryW", "DeleteFileW"): written.append(wstr(arg(0))); r = 1
    elif n in ("WriteFile", "SetFilePointer", "FlushFileBuffers", "CloseHandle", "GetFileAttributesW"): r = 1
    elif n in ("CreateThread", "LoadLibraryW"): r = 104; order.append(n + (" " + wstr(arg(0)) if n[0] == "L" else ""))
    elif n == "GetProcAddressW": r = stub(wstr(arg(1)))
    elif n == "FindFirstFileW": r = 0xFFFFFFFF
    elif n in ("CreateMutexW", "FindClose", "FindNextFileW", "GetFileSize", "GetSystemTime", "MoveFileW"): r = 0      # the shared log folder (ihu/applog.h): nothing there yet
    elif n == "CreateFileMappingW": k = wstr(arg(5)); maps.setdefault(k, alloc(arg(4))); r = 0x5000 + 4 * list(maps).index(k)
    elif n == "MapViewOfFile": r = list(maps.values())[(arg(0) - 0x5000) // 4]
    elif n == "MultiByteToWideChar": t = cstr(arg(2)); uc.mem_write(arg(4), t.encode("utf-16le") + b"\0\0"); r = len(t) + 1
    elif n == "wsprintfW":
        f, k, out, i = wstr(arg(1)), 2, "", 0
        while i < len(f):
            if f[i] == "%": out += wstr(arg(k)) if f[i + 1] == "s" else str(arg(k)); k += 1; i += 2
            else: out += f[i]; i += 1
        uc.mem_write(arg(0), out.encode("utf-16le") + b"\0\0"); r = len(out)
    # Qt
    elif n.startswith("??0QGuiApplication"): order.append("app " + " ".join(cstr(u32(arg(2) + 4 * i)) for i in range(1, u32(arg(1))))); r = arg(0)
    elif n.startswith("?fromWCharArray"): w32(arg(0), text(wstr(arg(1), arg(2)))); r = arg(0)
    elif n.startswith("?fromLocalFile"): w32(arg(0), u32(arg(1))); r = arg(0)
    elif n.startswith("?setSource"): sources.append(wstr(u32(arg(1)))); order.append("source")
    elif n == "??0QVariant@@QAA@H@Z": w32(arg(0), arg(1)); r = arg(0)
    elif n.startswith("?setProperty"): props[cstr(arg(1))] = u32(arg(2)); r = 1
    elif n.startswith("?rootObject"): r = 0 if NOQML and sources[-1].endswith("main.qml") else 0x7000F000
    elif n.startswith("?connect@"): links[cstr(arg(2))[1:]] = (arg(3), cstr(arg(4))[1:]); w32(arg(0), 1); r = arg(0)
    elif n.startswith("?startTimer"): timers[len(timers) + 1] = [arg(1), now + arg(1), arg(0)]; r = len(timers)
    elif n.startswith("?killTimer"): timers.pop(arg(1), None)
    elif n.startswith(("?show@", "?hide@")): told.append(n[1:5])
    elif n.startswith("?exec@"): stopped = "exec"; uc.emu_stop()
    # the HMI
    elif n.startswith("??0QIVI"): order.append("hmi"); r = arg(0)
    elif n.startswith("?getWidgetAttribute"): w32(arg(1), *layout); r = arg(1)
    elif n.startswith("?registerAppDescriptions"): tile = wstr(u32(arg(1))), wstr(u32(arg(3)))
    elif n.startswith("?requestGetStartUp"): w32(arg(1), 0, 0, 0, 0); r = arg(1)
    elif n.startswith(("?report", "?request")) and "QIVI" in n: told.append("%s %d" % (n[1:n.index("@")], arg(1)))
    elif n.startswith("??0"): r = arg(0)
    elif not n.startswith("?"): unknown.add(n)
    uc.reg_write(R[0], r & 0xFFFFFFFF)


uc.hook_add(UC_HOOK_CODE, on_call, begin=STUBS, end=STUBS + 0xEFFF)
SP = STACKS + 0x3FFF00


def call(fn, *args):
    for r, v in zip(R, args): uc.reg_write(r, v & 0xFFFFFFFF)
    uc.reg_write(UC_ARM_REG_SP, SP); uc.reg_write(UC_ARM_REG_LR, BACK | 1)
    try: uc.emu_start(fn, BACK)
    except UcError as e:
        print("\n".join(log)); sys.exit("CRASH on the %s: %s at %x" % (CPU, e, uc.reg_read(UC_ARM_REG_PC)))
    return uc.reg_read(R[0])


def emit(signal):
    """as Qt does it: the slot is found by its name in the program's hand-written meta-object"""
    receiver, slot = links[signal]
    meta = call(u32(u32(receiver)), receiver)
    strings, data = u32(meta + 4), u32(meta + 8)
    say = lambda i: bytes(uc.mem_read(strings + 16 * i + i32(strings + 16 * i + 12), i32(strings + 16 * i + 4))).decode()
    got = [say(u32(data + 4 * (u32(data + 20) + 5 * i))) + "()" for i in range(u32(data + 16))]
    call(u32(meta + 12), receiver, 0, got.index(slot), alloc(16))


def advance(ms):
    global now
    end = now + ms
    while now < end:
        now += 50
        for t in list(timers.values()):
            if t[1] <= now: t[1] = now + t[0]; call(u32(u32(t[2]) + 4 * 6), t[2], alloc(16))      # timerEvent is number 6 in QObject's vtable


def check(what, ok):
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok: fails.append(what)


LINE = '0x00000004 0x000000d9 "" "" 0:3:1:0:0x0a:2'
call(base + entry, 0x1000, 0, text(LINE), 5)
check("it starts and reaches the event loop", stopped == "exec")
check("the application object gets the unit's own command line", "app 0x00000004 0x000000d9   0:3:1:0:0x0a:2" in order)
check("application object, then the HMI, then the QML", [x for x in order if x.split()[0] in ("app", "hmi", "source")][:3] == [order[[x[:3] for x in order].index("app")], "hmi", "source"])
check("IVIExtension.dll is loaded late, not imported: %s" % dlls, "LoadLibraryW IVIExtension.dll" in order and not [d for d in dlls if "IVI" in d or "Victoria" in d])
check("Rescue.qml %s" % ("comes when main.qml cannot be loaded" if NOQML else "stays away"), sources[-1].endswith("Rescue.qml" if NOQML else "\\main.qml"))
emit("frameSwapped()")
advance(1000)
check("home screen: place, and the free part below the unit's banner", [props.get(k) for k in ("safeX", "safeY", "safeWidth", "safeHeight", "touchY", "layoutState")] == [8, 320, 748, 576, 499, 3])
check("window shown, tile text cleared", told.count("show") == 1 and "hide" not in told and tile == ("", ""))
told.clear(); emit("fullScreenAsked()")
check("full screen is asked for once, by the button", told == ["requestFullScreenView 0"] or [t.split()[0] for t in told] == ["requestFullScreenView"])
told.clear(); emit("notifyWillSetWidgetState()"); layout = (0, 0, 0, 0, 0, 0, 6); advance(500)
check("during the change it answers 'no capture' and stays visible", told == ["reportWillSetWidgetStateCompleted 1"])
layout = (10, 56, 748, 856, 10, 56, 4); told.clear(); emit("notifyDidSetWidgetState()")
check("full screen: new place, answered 'first draw completed'", told == ["reportDidSetWidgetStateCompleted 0"] and (props["safeY"], props["touchY"], props["safeHeight"]) == (56, 56, 856))
told.clear(); emit("notifyWillSetWidgetState()"); layout = (0, 0, 0, 0, 0, 0, 2); emit("notifyDidSetWidgetState()")
check("collapsed: hidden, name and picture given", "hide" in told and tile == ("Lichess", APP + "tile_icon.png"))
advance(7000)
check("the timers that go on: network permit and tile", sorted(t[0] for t in timers.values())[-1] == 500 and len(timers) == 2)
link = maps["SensusLichessLink"]; uc.mem_write(link + 4, b"Your move\0"); w32(link, 2); advance(600)
check("the tile says whose move it is", tile == ("Your move", APP + "tile_icon.png"))
check("written to: its own data folder and the logs all apps share %s" % sorted(set(written)), all(w.lower().startswith(("\\hdd3\\qt\\0x000000d9\\data", "\\hdd3\\homebrew\\logs\\lichess")) or w.lower() in ("\\hdd3\\homebrew", "\\hdd3\\homebrew\\logs") for w in written))
check("no call without a stand-in %s" % (sorted(unknown) or ""), not unknown)
if "-v" in sys.argv: print("\n".join(log))
sys.exit("FAILED: %s" % fails if fails else 0)
