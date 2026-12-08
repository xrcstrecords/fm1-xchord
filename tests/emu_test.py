#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""FM1-xchord's standalone package booted in fm1-emu's fm1-live (headless, a USB cable to the computer): the keys
in, the MIDI out (what the FM-1 sends over USB), the save across a reboot, Bluetooth's start.
  python3 -I tests/emu_test.py [build/xchord-0.1.fwsc] [build/xchord.elf]     (FM1_LIVE: fm1-live; Pillow for PNGs)
Outputs in build/emu/<case>/: usb.txt (fm1-live's output), screen.png, ram.bin.
Key script (FM1_BENCH_KEYS): `ms:id` presses, `ms:id^` lets go (note keys 14 + k, k 0 = F3 .. 26 = G5; buttons
OCT- 0, OCT+ 1, SEL 3, ARP 10, SEQ 11, PLAY 12), `ms:eN:clicks` turns encoder N (0 SELECT, 2..5 KNOB1..4)."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
LIVE = os.environ.get("FM1_LIVE", "fm1-live")
PKG = Path(sys.argv[1]) if len(sys.argv) > 1 else SRC / "build" / "xchord.fwsc"
ELF = Path(sys.argv[2]) if len(sys.argv) > 2 else SRC / "build" / "xchord.elf"
OUT = SRC / "build" / "emu"
# stock V15's radio calibration (the VM at 0xE8000), as AMBx's tests/ble_emu_test.py has it (Optimist's extract)
V15_VM = bytes.fromhex("""
55 aa aa 55 91 6a 20 00 0b 0b 2c 6b 70 00 01 07  04 07 0b 01 07 ea bb 40 04 00 00 00 00 00 00 00
00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  00 40 40 00 00 00 00 00 00 00 00 00 00 00 00 00
00 ff ff ff ff ff ff ff ff 00 02 00 02 00 02 00  02 00 02 00 02 00 02 00 02 35 1d 00 00 00 6c 40
01 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  00 00 00 00 00 97 71 e0 00 06 1a 00 00 ff ff ff
ff ff ff ff ff ff ff cc 6d 20 02 a1 55 5b 5b 78  78 a6 a6 60 60 60 fe fe fb fb 29 29 37 02 02 ac
ac e4 e4 30 30 30 27 27 56 56 c8 c8 ca ff ff ff""")
fails = []


def check(case, ok, why):
    print(f"  {'ok  ' if ok else 'FAIL'} {case}: {why}")
    if not ok:
        fails.append(case)


def symbols(path):
    """name -> address from an ELF32's symbol table"""
    d = path.read_bytes()
    shoff, = struct.unpack_from("<I", d, 0x20)
    shentsize, shnum = struct.unpack_from("<HH", d, 0x2E)
    secs = [struct.unpack_from("<IIIIIIIIII", d, shoff + i * shentsize) for i in range(shnum)]
    syms = {}
    for s in secs:
        if s[1] != 2:
            continue
        strtab = secs[s[6]]
        for k in range(s[5] // 16):
            name, value, size, info, other, shndx = struct.unpack_from("<IIIBBH", d, s[4] + 16 * k)
            n = d[strtab[4] + name:d.index(b"\0", strtab[4] + name)].decode()
            if n:
                syms.setdefault(n, value)
    return syms


def run(case, keys, ms, flash):
    """one boot: [(ms, status, d1, d2)] sent over USB, the RAM at the end"""
    out = OUT / case
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as wd:
        (Path(wd) / "work").mkdir()
        r = subprocess.run([LIVE, "--fwsc", str(PKG), "--flash", str(flash), "--usb", "--shot", str(ms)], cwd=wd,
                           capture_output=True, text=True,
                           env=dict(os.environ, FM1_BENCH_KEYS=keys, FM1_DUMPRAM=str(out / "ram.bin")))
        (out / "usb.txt").write_text(r.stdout + r.stderr)
        if r.returncode:
            raise SystemExit(f"{case}: fm1-live failed: {r.stderr[-400:]}")
        try:
            from PIL import Image
            img = Image.open(Path(wd) / "work" / "panel.ppm")
            img.save(out / "panel.png")
            sys.path.insert(0, os.environ.get("FM1_DOCK_TOOLS", "../fm1-dock/tools"))
            import dock
            lcd = dock.find_lcd(img)
            if lcd:
                lcd.save(out / "screen.png")
        except Exception:
            pass
    msgs = []
    for ln in r.stdout.splitlines():
        if "usb in:" in ln:
            t = int(ln.split("]")[0].strip("[ ").split()[0])
            b = [int(x, 16) for x in ln.split("usb in:")[1].split()]
            msgs.append((t, *b[:3]))
    return msgs, (out / "ram.bin").read_bytes()


def run_usb(case, keys, ms, flash, sends):
    """run() with MIDI into the FM-1 over USB (FM1_USB_SEND: 'ms:hex;...')"""
    os.environ["FM1_USB_SEND"] = sends
    try:
        return run(case, keys, ms, flash)
    finally:
        del os.environ["FM1_USB_SEND"]


def bench(case, keys, ms, flash):
    """one boot in --bench: the audio (s16 L R), the RAM at the end"""
    out = OUT / case
    out.mkdir(parents=True, exist_ok=True)
    wav = out / "audio.s16"
    with tempfile.TemporaryDirectory() as wd:
        r = subprocess.run([LIVE, "--fwsc", str(PKG), "--flash", str(flash), "--bench", str(ms)], cwd=wd,
                           capture_output=True, text=True,
                           env=dict(os.environ, FM1_BENCH_KEYS=keys, FM1_BENCH_WAV=str(wav), FM1_WARMUP_MS="100",
                                    FM1_DUMPRAM=str(out / "ram.bin")))
        (out / "bench.txt").write_text(r.stdout + r.stderr)
        if r.returncode:
            raise SystemExit(f"{case}: fm1-live failed: {r.stderr[-400:]}")
    a = wav.read_bytes()
    return struct.unpack(f"<{len(a) // 2}h", a), (out / "ram.bin").read_bytes()


def step_jitter(msgs, t_from, period):
    """the steps' first note-ons after t_from against an even grid of `period` ms from the first: the spread of
    their errors (max - min, ms) and how many steps"""
    ts = sorted(m[0] for m in msgs if m[1] & 0xF0 == 0x90 and m[3] and m[0] >= t_from)
    firsts = []
    for t in ts:
        if not firsts or t - firsts[-1] > period / 2:
            firsts.append(t)
    if len(firsts) < 2:
        return 999, len(firsts)
    e = [t - firsts[0] - period * round((t - firsts[0]) / period) for t in firsts]
    return max(e) - min(e), len(firsts)


# the jitter cases' keys: SEQ, the 16 steps tapped on; PLAY (INT) or arm (EXT) at 2600; from 2700 step 16 held and
# K1 turned +1 / -1 every 20 ms: a full redraw (the big name, all the columns) every frame while it plays
WK = [14 + k for k in (0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26)]   # 0.4.2: step s's key id (white)
JIT_TAPS = ",".join(f"{1500 + 60 * i}:{WK[i]},{1530 + 60 * i}:{WK[i]}^" for i in range(16))
JIT_TURN = f"2700:{WK[15]}," +",".join(f"{2720 + 40 * j}:e2:1,{2740 + 40 * j}:e2:-1" for j in range(60))
JIT_MAX = int(os.environ.get("XC_JIT_MAX", "3"))     # ms (fm1-live's times are whole ms)
JIT_EXT_SENDS ="2700:FA;" + ";".join(f"{2720 + 20 * i}:F8" for i in range(130))


def mon_jitter(ram, syms, period_ms, last_ms):
    """the firmware's own note-on times (xc_mon: fm1_ticks, 24 MHz, the last 256): the steps of the last
    `last_ms` against an even grid of `period_ms` from the first of them; the spread in us"""
    if "xc_mon" not in syms or "xc_mon_n" not in syms:
        return None
    base, n = syms["xc_mon"] - 0x01C00000, struct.unpack_from("<I", ram, syms["xc_mon_n"] - 0x01C00000)[0]
    t = [struct.unpack_from("<I", ram, base + 4 * (i & 255))[0] for i in range(max(0, n - 256), n)]
    us = [(x - t[-1]) % (1 << 32) for x in t]
    us = [u - (1 << 32) if u >= 1 << 31 else u for u in us]
    us = [u / 24.0 for u in us if u / 24.0 > -last_ms * 1000]
    firsts = []
    for u in us:
        if not firsts or u - firsts[-1] > period_ms * 500:
            firsts.append(u)
    p = period_ms * 1000.0
    e = [u - firsts[0] - p * round((u - firsts[0]) / p) for u in firsts]
    return round(max(e) - min(e)), len(firsts)


def big_text(ram, syms):
    """the app's big text drawn last (xc_app_big), None without the symbol"""
    if "xc_app_big" not in syms:
        return None
    a = syms["xc_app_big"] - 0x01C00000
    return ram[a:a + 40].split(b"\0")[0].decode("latin-1")


def ons(msgs, t0=0, t1=1 << 30):
    return [m[2] for m in msgs if m[1] & 0xF0 == 0x90 and m[3] and t0 <= m[0] < t1]


def jitter_cases(syms, fs):
    """the steps' jitter with a full redraw every frame, INT and EXT (fs: a flash file, started empty)"""
    fs.unlink(missing_ok=True)
    # (AUDITION off first, on SEQ SETUP: K1 turned on a held step would sound, and count as a step here)
    msgs, ram = run("jitter_int", f"1000:2,1020:2^,1040:2,1060:2^,1080:2,1100:2^,1120:2,1140:2^,1160:e2:-1,"
                    f"1200:2,1220:2^,1240:2,1260:2^,1300:11,1350:11^,{JIT_TAPS},2600:12,2650:12^,{JIT_TURN}", 5300, fs)
    j_int, n_int = step_jitter(msgs, 2590, 125)
    mi = mon_jitter(ram, syms, 125, 2400)
    if syms.get("xc_draw_us_max"):
        print(f"  the longest screen update: {struct.unpack_from('<I', ram, syms['xc_draw_us_max'] - 0x01C00000)[0]} us")
    fs.unlink(missing_ok=True)
    msgs, ram = run_usb("jitter_ext", f"1000:2,1020:2^,1040:2,1060:2^,1080:2,1100:2^,1110:e3:1,1120:2,1140:2^,"
                        f"1160:e2:-1,1200:2,1220:2^,1240:2,1260:2^,1300:11,1350:11^,"
                        f"{JIT_TAPS},2600:12,2650:12^,{JIT_TURN}", 5300, fs, JIT_EXT_SENDS)
    j_ext, n_ext = step_jitter(msgs, 2700, 120)
    me = mon_jitter(ram, syms, 120, 2400)
    print(f"  jitter: INT {j_int} ms over {n_int} steps, EXT {j_ext} ms over {n_ext} steps (USB out, whole ms); "
          f"in the firmware (us, steps): INT {mi}, EXT {me}")
    check("jitter", n_int >= 18 and n_ext >= 18 and j_int <= JIT_MAX and j_ext <= JIT_MAX and
          (mi is None or mi[0] <= JIT_MAX * 1000) and (me is None or me[0] <= JIT_MAX * 1000),
          f"steps on time with a full redraw every frame: INT {j_int} ms, EXT {j_ext} ms (at most {JIT_MAX})")


def main():
    print(f"package {PKG} ({PKG.stat().st_size} B)")
    OUT.mkdir(parents=True, exist_ok=True)
    syms = symbols(ELF) if ELF.exists() else {}
    if os.environ.get("XC_EMU_ONLY") == "jitter":  # (the jitter cases alone)
        jitter_cases(syms, OUT / "flash_seq.bin")
        print("all passed" if not fails else f"FAILED: {', '.join(fails)}")
        return 1 if fails else 0
    fl = OUT / "flash.bin"
    fl.unlink(missing_ok=True)

    # 1. scale mode, C major: C4 = C E G, let go; C#4 (outside) nothing; strum off; the keys' own velocity
    #    (KEYS, the default): a chord's notes share it, D4 soft (@20) below D4 hard (@127); the top row's G5
    #    (no sensing) the FIXED 100
    msgs, ram = run("scale", "1500:21,1800:21^,2000:22,2200:22^,2400:23@20,2600:23^,2800:23@127,3000:23^,"
                    "3200:40,3400:40^", 3700, fl)
    v = [m[3] for m in msgs if m[1] == 0x90 and m[3]]
    check("scale", ons(msgs) == [60, 64, 67, 62, 65, 69, 62, 65, 69, 79, 83, 86] and
          [m[2] for m in msgs if m[1] == 0x80][:3] == [60, 64, 67] and len(set(v[0:3])) == 1,
          f"C4: C E G, let go; C#4: nothing; D4: Dm twice; G5: G ({ons(msgs)})")
    check("velocity", len(v) == 12 and 0 < v[3] < v[6] and v[9:] == [100] * 3,
          f"KEYS: D4 soft {v[3] if len(v) > 3 else '-'} < hard {v[6] if len(v) > 6 else '-'}; G5 (top row, not "
          f"sensed) {v[9:]}")
    ble_st = syms.get("ble_st")
    if ble_st:
        check("ble_nocal", ram[ble_st - 0x01C00000] == 8, "no radio calibration in the flash: NO CALIBRATION, MIDI over USB")
    fg, fgdiv, bg = syms.get("fm1_led_fg"), syms.get("fm1_led_fg_div"), syms.get("fm1_led_bg")
    if fg and fgdiv and bg:
        f = ram[fg - 0x01C00000:fg - 0x01C00000 + 11]
        check("leds", ram[fgdiv - 0x01C00000] == 3 and bin(int.from_bytes(f, "little")).count("1") == 14 and
              not any(ram[bg - 0x01C00000:bg - 0x01C00000 + 11]),
              f"light 3: C major's 14 non-root keys lit one frame in three ({bin(int.from_bytes(f, 'little')).count('1')}"
              f" in fm1_led_fg, div {ram[fgdiv - 0x01C00000]})")

    # 2. white keys (ARP; 0.2: I on F3), the owner's example: F3 (C) held + OCT- (C#5) + 9 (A#3) sticks; F3
    #    again: Cmaj9 -1; then C4 (V = G) held + G#4 (the 2nd inversion): D G B
    msgs, ram = run("white", "1500:10,1550:10^,1800:14,2000:34,2100:34^,2200:19,2300:19^,2600:14^,2800:14,3100:14^,"
                    "3300:21,3400:29,3500:29^,3600:21^", 3900, fl)
    check("white", ons(msgs)[:3] == [60, 64, 67] and ons(msgs)[-11:-6] == [48, 52, 55, 59, 62] and
          ons(msgs)[-6:-3] == [67, 71, 74] and sorted(ons(msgs)[-3:]) == [74, 79, 83],
          f"F3 plays C, F3 + OCT- + 9 makes it Cmaj9 -1, kept for the next press; C4 (G) + G#4: /2 "
          f"({ons(msgs)[-11:]})")

    # 2b. NOTES (ARP twice): C4 alone sends C4; C#4 nothing; OCT+ (button 1): E4 sends E5
    msgs, ram = run("notes", "1500:10,1550:10^,1600:10,1650:10^,1800:21,1900:21^,2000:22,2100:22^,2200:1,2250:1^,"
                    "2400:25,2500:25^", 2800, fl)
    check("notes", ons(msgs) == [60, 76], f"NOTES: C4 = 60 alone, C#4 nothing, OCT+ E4 = 76 ({ons(msgs)})")

    # 2c. NOTES, 0.3: E4 C4 G4... held together (A3 too): the notes alone as before; the screen (screen.png,
    #     looked at by eye; panel.png when no LCD crop) shows the chord they make, "Am7 (vi)" in C major
    msgs, ram = run("notes_chord", "1500:10,1550:10^,1600:10,1650:10^,1800:25,1820:21,1840:28,1860:18", 2400, fl)
    check("notes_chord", sorted(ons(msgs)) == [57, 60, 64, 67] and not [m for m in msgs if m[1] & 0xF0 == 0x80],
          f"NOTES: E4 C4 G4 A3 held, each its own note ({ons(msgs)}); screen: build/emu/notes_chord/screen.png")

    # 3. the save: SEL + D4 selects, KNOB1 +3 = 9, KNOB3 -1; 2 s after the last change, nothing sounding, it is
    #    saved; the next boot plays D4 as Dm9 -1 (run 2 ended before its autosave: this one starts in SCALE mode)
    msgs, ram = run("edit", "1500:3,1600:23,1700:23^,1800:3^,2000:e2:3,2200:e4:-1,5000:23,5300:23^", 5600, fl)
    first = ons(msgs, 4900)
    check("edit", first == [50, 53, 57, 60, 64], f"SEL + D4, K1 +3, K3 -1: D4 is Dm9 -1 ({first})")
    msgs, ram = run("reboot", "1500:23,1800:23^", 2200, fl)
    check("save", ons(msgs) == [50, 53, 57, 60, 64], f"after a reboot: D4 still Dm9 -1 ({ons(msgs)})")

    # 3b. the settings' place (0.2): 0xFE000, nothing written at 0.1's 0xDE000 / 0xDF000 (the dock's deploy area)
    b = fl.read_bytes()
    check("flash", b[0xFE000:0xFE004] == b"X0X0" and b"X0X0" not in (b[0xDE000:0xDE004], b[0xDF000:0xDF004]),
          f"saved at 0xFE000 ({b[0xFE000:0xFE004]!r}), nothing at 0xDE000 / 0xDF000")

    # 4. strum (FX: setup, KNOB3 +10 clicks = 20 ms) and HOLD (LFO, 0.4); FX four more times: VELOCITY, SOUND,
    #    BLUETOOTH, PERFORMANCE
    msgs, ram = run("strum", "1500:2,1550:2^,1600:e4:10,1700:2,1750:2^,1760:2,1800:2^,1810:2,1840:2^,1850:2,1870:2^,"
                    "1880:2,1890:2^,"
                    "1900:5,1950:5^,2000:21,2100:21^,2600:23,2700:23^", 3200, fl)
    c = [m for m in msgs if m[1] == 0x90 and 1990 <= m[0] < 2400]
    gaps = [c[i + 1][0] - c[i][0] for i in range(len(c) - 1)]
    offs_c = [m for m in msgs if m[1] == 0x80 and m[2] == 60]
    check("strum", len(c) == 3 and all(15 <= g <= 30 for g in gaps), f"strum 20 ms: C E G {gaps} ms apart")
    check("hold", offs_c and offs_c[0][0] >= 2590, f"HOLD: C let go at 2100 sounds on until D4 at 2600 "
          f"(off at {offs_c[0][0] if offs_c else '-'} ms)")

    # 4b. presets: SAVE (button 9) = slot 1 (D4 Dm9 -1 from the edit case); SELECT (e0) +1 = slot 2, empty,
    #     the state kept; SEL + D4, K1 -3: a triad; SAVE = slot 2; SELECT -1: D4 Dm9 -1 again; +1: D4 Dm -1;
    #     then GLO (button 7): channel 2
    msgs, ram = run("preset", "1500:9,1550:9^,1700:e0:1,1800:3,1850:23,1900:23^,1950:3^,2000:e2:-3,2100:9,2150:9^,"
                    "2300:e0:-1,2500:23,2600:23^,2700:e0:1,2900:23,3000:23^,3100:7,3150:7^,3300:23,3400:23^", 3700, fl)
    a, b2 = ons(msgs, 2400, 2650), ons(msgs, 2850, 3050)
    ch2 = [m for m in msgs if m[1] == 0x91 and m[3]]
    check("preset", a == [50, 53, 57, 60, 64] and b2 == [50, 53, 57] and [m[2] for m in ch2] == [50, 53, 57],
          f"slot 1: D4 {a}; slot 2: D4 {b2}; GLO: channel 2 ({len(ch2)} notes on ch2)")

    # 5. Bluetooth with stock's calibration in the flash: the radio starts, ADVERTISING; MIDI over USB as before
    f2 = OUT / "flash_vm.bin"
    shutil.copy(fl, f2)
    b = bytearray(f2.read_bytes())
    b[0xE8000:0xE8000 + len(V15_VM)] = V15_VM
    f2.write_bytes(b)
    msgs, ram = run("ble", "2500:38,2800:38^", 4000, f2)
    if ble_st:
        check("ble_adv", ram[ble_st - 0x01C00000] == 2, f"V15's VM: the radio starts, advertising (state "
              f"{ram[ble_st - 0x01C00000]})")
    check("ble_usb", len(ons(msgs)) >= 3, f"MIDI over USB with the radio on ({ons(msgs)})")

    # 6. 0.1's settings (version 1 at 0xDE000, X0X's object header) and nothing at 0xFE000: taken (E4 = Em7,
    #    FIXED 90), then saved again at 0xFE000 as 0.2's
    f3 = OUT / "flash_v01.bin"
    b = bytearray(fl.read_bytes())
    b[0xFE000:0xFF000] = b"\xff" * 0x1000
    sk = bytearray(4 * 27)
    sk[4 * 11] = 2                                  # E4: XC_SEVEN
    v1 = struct.pack("<IHH4B6B2B4B", 0x44524843, 1, 196, 0, 0, 0, 0, 90, 0, 0, 0, 0, 0, 0, 0, 0, 64, 64, 127) + \
        bytes(sk) + bytes(4 * 16)
    assert len(v1) == 196
    hdr = struct.pack("<IHHIIIII", 0x30583058, 0, 0, 1, len(v1), zlib.crc32(v1), 0xFFFFFFFF, 0xFFFFFFFF)
    hdr += struct.pack("<I", zlib.crc32(hdr))
    b[0xDE000:0xDF000] = b"\xff" * 0x1000
    b[0xDE000:0xDE000 + 32] = hdr
    b[0xDE100:0xDE100 + len(v1)] = v1
    f3.write_bytes(b)
    msgs, ram = run("migrate", "1500:25,1700:25^", 4500, f3)
    b = f3.read_bytes()
    check("migrate", ons(msgs) == [64, 67, 71, 74] and all(m[3] == 90 for m in msgs if m[1] == 0x90) and
          b[0xFE000:0xFE004] == b"X0X0" and b[0xDE000:0xDE020] == hdr,
          f"0.1's save: E4 = Em7 at 90 ({ons(msgs)}), saved again at 0xFE000, 0xDE000 left as it was")

    # 7. the sequencer (0.4.2: the steps are the white keys; a new flash): SEQ; F3 tapped (step 1: I = C E G); G3
    #    held + K1 +4 (step 2: V = G B D); C4 tapped (step 5: I); PLAY at 2600: 120 bpm, a step 125 ms. Then F3 held
    #    and F4 (step 8) pressed: step 1's length 8, the screen `LENGTH: 8`, steps 1..8 lit (build/emu/seq/panel.png)
    fs = OUT / "flash_seq.bin"
    fs.unlink(missing_ok=True)
    seq_keys = (f"1500:11,1550:11^,1700:{WK[0]},1750:{WK[0]}^,1900:{WK[1]},2000:e2:4,2100:{WK[1]}^,"
                f"2300:{WK[4]},2350:{WK[4]}^,2600:12,2650:12^")
    msgs, ram = run("seq", seq_keys + f",4700:{WK[0]},4800:{WK[7]},4850:{WK[7]}^", 5000, fs)
    on = [(m[0], m[2]) for m in msgs if m[1] == 0x90 and m[3] and m[0] >= 2590]
    t0 = on[0][0] if on else 0
    want = [(0, 60), (0, 64), (0, 67), (125, 67), (125, 71), (125, 74), (500, 60), (500, 64), (500, 67),
            (2000, 60), (2000, 64), (2000, 67), (2125, 67), (2125, 71), (2125, 74)]
    got = [(t - t0, n) for t, n in on if t - t0 < 2400]
    check("seq", [n for _, n in got] == [n for _, n in want] and
          all(abs(g[0] - w[0]) <= 8 for g, w in zip(got, want)),
          f"white-key steps 1 (C), 2 (G), 5 (C) at 0 / 125 / 500 ms, again at 2000 ({got})")
    offs = [m[0] - t0 for m in msgs if m[1] == 0x80 and m[2] == 60 and 2590 <= m[0] < 4400]
    check("seq_len", offs[:1] and abs(offs[0] - 125) <= 8, f"step 1's notes end 1 step (125 ms) later ({offs[:3]})")
    big = big_text(ram, syms)
    check("seq_endstep", big in (None, "LENGTH: 8"), f"step 1 held, F4 pressed: the screen says {big!r} "
          f"(build/emu/seq/panel.png: steps 1..8 lit)")
    # 7a. a knob turned on a held step: K3 -2 (fast: VEL 92) while F3 is held: `VEL: 92` big (seq_vel/panel.png)
    fs.unlink(missing_ok=True)
    msgs, ram = run("seq_vel", seq_keys + f",4700:{WK[0]},4800:e4:-2", 5000, fs)
    big = big_text(ram, syms)
    check("seq_knob", big in (None, "VEL: 98"), f"step 1 held, K3 two clicks down: {big!r} "
          f"(build/emu/seq_vel/panel.png)")

    # 7b. the black keys and the end steps, then played: step 1 (F3) held + A#3 (9): Cmaj9, + F4: length 8; step 13
    #     (D5) held, K1 +8 (D4), + G3 (step 2): 6, round the loop; step 14 (E5) held, K1 +12 (A4), + F5 twice at
    #     once: INF. PLAY at 3000
    fs.unlink(missing_ok=True)
    msgs, ram = run("seq_edit", f"1500:11,1550:11^,1700:{WK[0]},1750:19,1780:19^,1850:{WK[7]},1880:{WK[7]}^,"
                    f"1950:{WK[0]}^,2100:{WK[12]},2150:e2:8,2200:{WK[1]},2230:{WK[1]}^,2300:{WK[12]}^,2400:{WK[13]},"
                    f"2450:e2:12,2500:{WK[14]},2520:{WK[14]}^,2600:{WK[14]},2620:{WK[14]}^,2700:{WK[13]}^,"
                    "3000:12,3050:12^", 5600, fs)

    def at(st, note):
        return [m[0] for m in msgs if m[1] == st and m[2] == note and (st == 0x80 or m[3]) and m[0] >= 2990]
    on1, off1, on13, off13, on14 = at(0x90, 71), at(0x80, 71), at(0x90, 62), at(0x80, 62), at(0x90, 69)
    t0 = on1[0] if on1 else 0
    check("seq_edit", bool(on1 and off1 and on13 and off13) and abs(off1[0] - t0 - 1000) <= 8 and
          abs(on13[0] - t0 - 1500) <= 8 and abs(off13[0] - on13[0] - 750) <= 8,
          f"A#3: step 1 is Cmaj9 (B4 on), F4: 8 steps (off {off1[0] - t0 if off1 else '-'} ms); step 13 6 steps round "
          f"the loop ({off13[0] - on13[0] if off13 and on13 else '-'} ms)")
    check("seq_inf", len(on14) == 1 and abs(on14[0] - t0 - 1625) <= 8 and not at(0x80, 69),
          f"F5 tapped twice while E5 held: step 14 INF, on once at {on14[0] - t0 if on14 else '-'} ms, never off")

    # 7c. the same as 7 with SCREEN SOFT (FX: setup, K4 +1, FX five times back): build/emu/seq_soft/panel.png
    fs.unlink(missing_ok=True)
    msgs, ram = run("seq_soft", "1200:2,1230:2^,1260:e5:1,1300:2,1330:2^,1340:2,1360:2^,1380:2,1400:2^,1420:2,"
                    "1440:2^,1460:2,1480:2^," + seq_keys + f",4700:{WK[0]},4800:{WK[7]},4850:{WK[7]}^", 5000, fs)
    check("seq_soft", len(ons(msgs, 2590)) >= 15, f"SOFT: the sequence plays ({len(ons(msgs, 2590))} notes); "
          f"build/emu/seq_soft/panel.png")

    # 7b. EXT: FX three times (SOUND), K2 +1 = EXT; SEQ, F3 tapped, PLAY arms; over USB: Start at 2200, the clock every
    #     20 ms (125 bpm: a step 120 ms) from 2220, Stop at 4300
    fs.unlink(missing_ok=True)
    sends = "2200:FA;" + ";".join(f"{2220 + 20 * i}:F8" for i in range(100)) + ";4300:FC"
    msgs, ram = run_usb("seq_ext", "1500:2,1550:2^,1560:2,1600:2^,1610:2,1650:2^,1700:e3:1,1800:11,1850:11^,"
                        "1900:14,1950:14^,2000:12,2050:12^", 4600, fs, sends)
    c = [m[0] for m in msgs if m[1] == 0x90 and m[2] == 60 and m[3] and m[0] >= 2100]
    late = [m for m in msgs if m[1] & 0xF0 == 0x90 and m[3] and m[0] > 4310]
    check("seq_ext", len(c) == 2 and abs(c[0] - 2220) <= 10 and abs(c[1] - 4140) <= 10 and not late,
          f"armed: step 1 on the first clock after Start (~2220) and 96 clocks later (~4140), nothing after Stop ({c})")

    jitter_cases(syms, fs)

    # 8. SOUND (FX three times, K1 +1 = EPIANO; MASTER up): C4 held 2000..2600 sounds; OFF: silent. Then PAD and
    #    DUBSTAB with 4 chords held (8 voices): the render's time a half (5.8 ms) for the CPU
    fs.unlink(missing_ok=True)
    keys = "1000:pot:1023,1500:2,1550:2^,1560:2,1600:2^,1610:2,1650:2^,1700:e2:{},2000:21,2600:21^"
    a, ram = bench("sound", keys.format(1), 3200, fs)
    peak = max(abs(v) for v in a) if a else 0
    fs.unlink(missing_ok=True)
    a0, ram = bench("sound_off", keys.format(0), 3200, fs)
    peak0 = max(abs(v) for v in a0) if a0 else 0
    check("sound", peak > 1000 and peak0 == 0, f"EPIANO: C4's chord sounds (peak {peak} of 32767, "
          f"{len(a) // 2} frames); OFF: silent (peak {peak0})")
    us = syms.get("xc_audio_us")
    for name, k in (("EPIANO", 1), ("PAD", 3), ("DUBSTAB", 2)):
        fs.unlink(missing_ok=True)
        a, ram = bench("sound_cpu", "1000:pot:1023,1500:2,1550:2^,1560:2,1600:2^,1610:2,1650:2^,"
                       f"1700:e2:{k},2000:21,2010:23,2020:25,2030:28", 2600, fs)
        if us:
            t = struct.unpack_from("<I", ram, us - 0x01C00000)[0]
            check("sound_cpu", 0 < t < 2900, f"{name}, 8 voices: {t} us a 5,805 us half ({100 * t / 5805:.1f} % of the "
                  f"CPU in fm1-emu's 240 MHz model)")
    print("all passed" if not fails else f"FAILED: {', '.join(fails)}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
