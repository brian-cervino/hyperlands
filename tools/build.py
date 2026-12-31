#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
"""Build Felucca: the app, the update loader and an installable .fwsc package.

  tools/build.py [--release X.Y[-suffix]]

Outputs in build/: felucca.bin (app), loader/ota.bin (update loader),
felucca.fwsc (package). A release build (--release X.Y) writes felucca-X.Y.fwsc and a folder
release-X.Y/ with the package, the app, SHA256SUMS, the sample attribution and the licence files.
See BUILDING.md for the toolchain and the SDK.

BOARD=smk37 in the environment builds for the M-VAVE SMK-37 Pro instead of the FM-1, with MODEL=elite for the SMK-37 Elite
(the same keyboard under another name, which its updater asks for): everything goes into build/smk37/, build/smk37-elite/
(felucca-smk37.fwsc, felucca-smk37-X.Y.fwsc), with that keyboard's hardware layer (firmware/bsp-smk37), its own update
loader and its flash layout. The FM-1's build takes no notice of any of it.

The JieLi toolchain is Linux x86-64 only. JIELI_TOOLCHAIN points at it; on
macOS (or with JIELI_DOCKER=1) each tool runs in a linux/amd64 container.
"""
import argparse
import hashlib
import json
import os
import platform
import re
import shutil
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
FW = SRC / "firmware"
BOARD = os.environ.get("BOARD") or "fm1"      # fm1, or smk37 (above)
if BOARD not in ("fm1", "smk37"):
    raise SystemExit(f"BOARD={BOARD}: fm1 or smk37")
SMK = BOARD == "smk37"
MODELS = {"pro": ("SMK-37 Pro", ""), "elite": ("SMK-37 Elite", "-elite")}      # MODEL -> its name, its files' suffix
if os.environ.get("MODEL", "pro") not in MODELS:
    raise SystemExit(f"MODEL: {' or '.join(MODELS)}")
SMK_NAME, SMK_SFX = MODELS[os.environ.get("MODEL", "pro")]
OUT = SRC / "build" / f"smk37{SMK_SFX}" if SMK else SRC / "build"
GEN = OUT / "gen"
LDR = OUT / "loader"
sys.path.insert(0, str(SRC / "tools"))
import fm1pkg_make  # noqa: E402
import lz4blk  # noqa: E402
import style  # noqa: E402  (the style built)

APP_XIP = 0x02000120                # app.bin offset 0 in the XIP map; the SPL jumps here
APP_SLOT = fm1pkg_make.BOARDS[BOARD][0]
LOADER_LOAD = 0x01C0A800
LOADER_NAME = b"usb_hid_ota.bin"    # the file name the SPL looks for
DOCKER_IMAGE = os.environ.get("JIELI_DOCKER_IMAGE", "debian:bookworm-slim")
CFLAGS = ["-Os", "-ffunction-sections", "-fno-builtin", "-Wall", "-Wno-unused-function"]
LINE = re.compile(r"^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*\t(.*)$")

# SDK files of AC79NN_SDK_V1.2.1_2023-12-13 (the tested version)
SDK_SHA256 = {
    "uboot.boot": "4e3b4c220dc96641cb5a723f41e68ce41d5261ae9434bb33fbd7f2c59976ded4",
    "cfg_tool.bin": "276579954f076886a6a7694f65dc71c034a63a2c204b76749065c0ac7b010d1b",
    "cfg/eq_cfg_hw.bin": "41167491bffed4651750719c973d2758adeb9021a5670d02d6a53c85ed80ea7d",
}

PRODUCT = f"{SMK_NAME}_900" if SMK else "FM-1_900"      # package identity of a plain build
RELEASE_PRODUCT = json.loads(style.path("site.json").read_text()).get("number_smk37" + SMK_SFX.replace("-", "_") if SMK else "number")
                                    # .. of every release: the firmware's own number, the same from version to version
                                    # (site.json; one that no other firmware on The Firmware Hub has. Hyperlands'
                                    # FM-1_4857: Felucca's scheme, FM-1_9XY, made 1.1 another firmware's FM-1_911)
VERSION = None                      # FELUCCA_VERSION for release builds (default: firmware/src/felucca.c)
# FELUCCA_CPU2 (firmware/src/felucca.c), unset or 1, the default (1.6.1): the second core is built in, its entry and
# stacks (firmware/bsp/chip/fm1_cpu1.S) linked and its waiting loop (.c1_text) checked; MENU > SYSTEM > 2ND CORE starts it
# (OFF by default: one core, as 1.6). FELUCCA_CPU2=0: none of it is built (1.6's one-core code and RAM)
CPU2 = os.environ.get("FELUCCA_CPU2") != "0"


def toolchain():
    tc = os.environ.get("JIELI_TOOLCHAIN")
    if not tc or not (Path(tc) / "pi32v2" / "bin" / "clang").exists():
        raise SystemExit("JIELI_TOOLCHAIN must point at the JieLi Linux toolchain "
                         "(the directory with pi32v2/ and common/; see tools/get_toolchain.sh)")
    return Path(tc).resolve()


def use_docker():
    native = platform.system() == "Linux" and platform.machine() in ("x86_64", "AMD64")
    return os.environ.get("JIELI_DOCKER", "0" if native else "1") == "1"


def tc(tool, *args):
    """run a toolchain binary (pi32v2/bin/..., common/bin/...) with cwd SRC; paths relative to SRC"""
    rel = [str(Path(a).resolve().relative_to(SRC)) if isinstance(a, Path) else a for a in args]
    if tool == "cc":                # the toolchain's cc wrapper needs python3; call clang directly
        tool, rel = "pi32v2/bin/clang", ["-target", "pi32v2", *rel]
    if use_docker():
        cmd = ["docker", "run", "--rm", "--platform", "linux/amd64", "-v", f"{SRC}:/work",
               "-v", f"{toolchain()}:/opt/jieli:ro", "-w", "/work", DOCKER_IMAGE, f"/opt/jieli/{tool}", *rel]
    else:
        cmd = [str(toolchain() / tool), *rel]
    r = subprocess.run(cmd, cwd=SRC, capture_output=True, text=True)
    if r.returncode:
        sys.stderr.write(r.stdout + r.stderr)
        raise SystemExit(f"build: {tool} failed")
    if r.stderr.strip():
        sys.stderr.write(r.stderr)
    return r.stdout


def tc_all(*cmds):
    with ThreadPoolExecutor(len(cmds)) as ex:
        return list(ex.map(lambda c: tc(*c), cmds))


def generate():
    """generated headers (UI fonts, icons, keycaps, palettes, tables, samples)"""
    GEN.mkdir(parents=True, exist_ok=True)
    for old in ("felucca_font.h", "felucca_icons.h"):     # headers of the bitmap font and icon atlas
        (GEN / old).unlink(missing_ok=True)
    tools = SRC / "tools"
    cmds = [[tools / "gen_aa_font.py", GEN / "ui_fonts.h", "--preset", "inter-tight"],
            [tools / "gen_aa_icons.py", GEN / "ui_icons.h"],
            [tools / "gen_aa_keycaps.py", GEN / "ui_keycaps.h"],
            [tools / "gen_ui_palettes.py", GEN / "ui_palettes.h"],
            [tools / "gen_tables.py", GEN / "felucca_tables.h"],
            [tools / "gen_fm6_patches.py", GEN / "felucca_fm6.h"],
            [tools / "gen_samples.py", GEN / "felucca_samples.h"],
            [tools / "gen_adpcm.py", GEN / "felucca_adpcm.h"],
            [tools / "gen_sk_tables.py", GEN / "sk_tables.h"],   # FM-1 SK: the SK-ONE kit (sk_voice.c)
            [tools / "gen_kv_tables.py", GEN / "kv_tables.h"],   # .. the prototype's other kits (kv_voice.c)
            [tools / "gen_sy_tables.py", GEN / "felucca_sy.h"]]   # FM-1 SK: the prototype's analog voice (sy_voice.c)
    procs = [subprocess.Popen([sys.executable, *map(str, c)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              text=True) for c in cmds]
    failed = []
    for c, p in zip(cmds, procs):
        sys.stdout.write(p.communicate()[0])
        if p.returncode:
            failed.append(c[0].name)
    if failed:
        raise SystemExit(f"build: {', '.join(failed)} failed")


# ---- update loader

def crc16(d, c=0):
    for b in d:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) if c & 0x8000 else c << 1
        c &= 0xFFFF
    return c


def ldr_head(dcrc, a, b, attr, name):
    body = struct.pack("<HIIBBH16s", dcrc, a, b, attr, 0, 0, name)
    return struct.pack("<H", crc16(body)) + body


def ldr_wrap(image):
    """ota.bin = outer JLFS head (32 B) + inner head (32 B, load address) +
    blocks [clen u32][dlen u32][LZ4 block], dlen 4096 except the last"""
    blocks = bytearray()
    for i in range(0, len(image), 4096):
        raw = image[i:i + 4096]
        c = lz4blk.compress(raw)
        if len(c) > 4096 or lz4blk.decompress(c) != raw:
            raise SystemExit(f"loader: block {i // 4096} does not compress below 4096 B")
        blocks += struct.pack("<II", len(c), len(raw)) + c
    inner = ldr_head(crc16(image), len(image), LOADER_LOAD, 0, LOADER_NAME)
    body = inner + bytes(blocks)
    return ldr_head(crc16(body), 0x20, len(body), 0x41, LOADER_NAME) + body


# The hardware layer: firmware/hal (Felucca's own, while it moves) first, then felucca-bsp (the submodule
# firmware/bsp, MPL-2.0): its chip layer and the FM-1's board code. A file in hal/ wins over the BSP's.
# The SMK-37: firmware/bsp-smk37, the same BSP's newer branch that has that keyboard (its board before its chip layer: the
# board's flash map must be the one found), and nothing of hal/, which is the FM-1's.
BSP = FW / ("bsp-smk37" if SMK else "bsp")
HAL_DIRS = ((BSP / "boards" / "smk37", BSP / "chip") if SMK else
            (FW / "hal", FW / "bsp" / "chip", FW / "bsp" / "boards" / "fm1"))
HAL_INC = [f"-I{d.relative_to(SRC)}" for d in HAL_DIRS]


def hal_file(name):
    return next(d / name for d in HAL_DIRS if (d / name).exists())


def build_loader():
    LDR.mkdir(parents=True, exist_ok=True)
    src = FW / "loader"
    flags = [*CFLAGS, *HAL_INC, "-Ifirmware/src"]
    if SMK:                         # the BSP's loader: it knows this keyboard, and refuses a package made for another
        src = BSP / "loader"
        flags = [*CFLAGS, *HAL_INC, "-DLDR_SMK37", f'-DLDR_MODEL="{SMK_NAME}"']
    tc_all(("cc", "-c", src / "crt0_ldr.S", "-o", LDR / "crt0_ldr.o"),
           ("cc", *flags, "-c", src / "loader.c", "-o", LDR / "loader.o"))
    elf = LDR / "loader.elf"
    tc("pi32v2/bin/ld", "--gc-sections", "-e", "_start", "-T", src / "loader.ld",
       LDR / "crt0_ldr.o", LDR / "loader.o", "-o", elf)
    _, dis, hdr, syms = tc_all(("common/bin/objcopy", "-O", "binary", "-j", ".text", elf, LDR / "loader.bin"),
                               ("common/bin/objdump", "-d", elf),
                               ("common/bin/objdump", "-h", elf),
                               ("common/bin/objdump", "-t", elf))
    (LDR / "loader.dis").write_text(dis)
    for ln in hdr.splitlines():     # the loader rewrites the flash: nothing may run from XIP
        p = ln.split()
        if len(p) > 4 and p[1].startswith(".") and int(p[3], 16) >= 0x02000000 and int(p[2], 16):
            raise SystemExit(f"loader: section {p[1]} at {p[3]} is outside RAM")
    image = (LDR / "loader.bin").read_bytes()
    if not image or len(image) > 0x14000:
        raise SystemExit("loader: image empty or too big")
    ota = ldr_wrap(image)
    (LDR / "ota.bin").write_bytes(ota)
    bss = [int(ln.split()[0], 16) for ln in syms.splitlines() if ln.rstrip().endswith("_bss_end")]
    print(f"loader: image {len(image)} B at {LOADER_LOAD:#x}" + (f", bss end {bss[0]:#x}" if bss else ""))
    print(f"loader: ota.bin {len(ota)} B")
    return ota


# ---- app

SMK_MEMORY = {"RAMTEXT": -96, "RAM": 352, "POOL": -256}


def style_ld():
    """OUT/app.ld: firmware/app.ld with the style's own borders (its memory.json: bytes more or less for RAMTEXT, RAM and
    POOL, the same SRAM one after another, so they add up to nothing). A style without the file: app.ld as it is"""
    t, f = (FW / "app.ld").read_text(), style.path("memory.json")
    move = json.loads(f.read_text(encoding="utf-8")) if f.exists() else {}
    names = ("RAMTEXT", "RAM", "POOL")
    if SMK:                         # its panel (37 keys, 16 pads and their factory curves) takes more, no key pressure less
        for n, v in SMK_MEMORY.items():
            move[n] = move.get(n, 0) + v
    if set(move) - set(names) or sum(move.values()) or any(v % 32 for v in move.values()):
        raise SystemExit(f"{f}: RAMTEXT, RAM and POOL, in steps of 32 bytes, adding up to 0")
    at = 0
    for n in names:
        def moved(m):
            return f"{m[1]}0x{int(m[2], 0) + at:08X}{m[3]}0x{int(m[4], 0) + move.get(n, 0):X}"
        t, k = re.subn(rf"^(\s*{n}\s*\([rwx]+\)\s*:\s*ORIGIN\s*=\s*)(\w+)(,\s*LENGTH\s*=\s*)(\w+)", moved, t, flags=re.M)
        if k != 1:
            raise SystemExit(f"app.ld: no {n}")
        at += move.get(n, 0)
    if SMK:                         # its app slot is longer
        t, k = re.subn(r"(XIP\s*\(rx\)\s*:\s*ORIGIN = 0x02000120, LENGTH = )0x8DFBC", rf"\g<1>{APP_SLOT:#x}", t)
        if k != 1:
            raise SystemExit("app.ld: the XIP line was not found")
    (OUT / "app.ld").write_text(t)


def ld_regions():
    """the MEMORY regions of the build's app.ld: name -> (origin, length)"""
    regs = {}
    for m in re.finditer(r"^\s*(\w+)\s*\([rwx]+\)\s*:\s*ORIGIN\s*=\s*(\w+),\s*LENGTH\s*=\s*(\w+)",
                         (OUT / "app.ld").read_text(), re.M):
        n = m.group(3)
        regs[m.group(1)] = (int(m.group(2), 0), int(n[:-1], 0) * 1024 if n.endswith("K") else int(n, 0))
    return regs


# FM-1 SK (Nov 30): the AC79's single-precision FPU (the SDK's own flags, as fm1-base uses them; no fused multiply-add,
# so a host build computes the same samples). FM1SK_FPU=0: Felucca's build (no FPU instructions)
FPU = ["-mcpu=r3", "-mfprev1", "-ffp-contract=off"] if os.environ.get("FM1SK_FPU") != "0" else []
# FM-1 SK (Nov 30): the app at -O2 (the sound, the audio ISR's paths), the main loop's UI / stores / editor still
# minsize (tools/size_fns.py marks them, as before). FM1SK_O2=0: -Os as Felucca builds it
OPT = "-O2" if os.environ.get("FM1SK_O2") != "0" else "-Os"


def build_app():
    flags = [OPT if f == "-Os" else f for f in CFLAGS] + FPU + [*HAL_INC, "-Ifirmware/src", f"-I{GEN.relative_to(SRC)}",
                                                                "-DFM1SK_RT=1", "-DFM1SK_UI=1", "-DFM1SK_SONG=1"]
    # (Dec 21: the name a computer shows for the FM-1, MIDI and audio: the style's; "FM-1" kept in it, so
    # every FM-1 tool (the installer, the official one back to stock) still finds it)
    usb = json.loads(style.path("site.json").read_text())["name"]
    flags.append(f'-DFELUCCA_USB_PRODUCT="{usb} {"SMK-37" if SMK else "FM-1"}"')
    if SMK:
        flags.append("-DBOARD_SMK37=1")
        flags.append(f'-DSMK_MODEL="{SMK_NAME}"')
    flags += style.cflags()                            # the style built: styles/<STYLE>/style.h (sk_rt.c: the device's 64-bit divides; Dec 17: the screen's
                                                                # start-up speed no longer set here: firmware/bsp is left as its source, and lcd.c sets the running speed, LCD_BAUD)
    for flag in ("FELUCCA_FLASH", "FELUCCA_OTA", "FELUCCA_OTA_DRYRUN", "FELUCCA_OTA_RAMONLY", "FELUCCA_CDC",
                 "FELUCCA_UART", "FELUCCA_UAC", "FELUCCA_UAC_TONE", "FELUCCA_UAC_48K", "FELUCCA_ICONS", "FELUCCA_SLICE", "FELUCCA_FM4",
                 "FELUCCA_CDC_DEFAULT", "FELUCCA_UAC_AS_FIRST", "FELUCCA_UAC_MIDI_LAST", "FELUCCA_CPU2", "FELUCCA_ADPCM"):
        v = os.environ.get(flag)    # unset: the default in firmware/src/felucca.c
        if v in ("0", "1"):
            flags.append(f"-D{flag}={v}")
    v = os.environ.get("FELUCCA_USB_LAYOUT")   # firmware/src/usb.c: how the USB composite presents itself (#67), 0..3
    if v in ("0", "1", "2", "3"):
        flags.append(f"-DFELUCCA_USB_LAYOUT={v}")
    flags.append(f'-DFELUCCA_ID="{PRODUCT}"')
    if VERSION:
        flags.append(f'-DFELUCCA_VERSION="{VERSION}"')
    # felucca.c goes to LLVM IR without the optimizer, the main-loop functions (UI, stores, editor) are
    # marked minsize (tools/size_fns.py), then the IR is compiled at OPT (FM-1 SK: -O2; Felucca -Os). FELUCCA_SIZE=0:
    # OPT everywhere
    size = os.environ.get("FELUCCA_SIZE") != "0"
    cmain = (("cc", *flags, "-S", "-emit-llvm", "-Xclang", "-disable-llvm-optzns", "-c",
              FW / "src" / "felucca.c", "-o", OUT / "felucca.ll") if size else
             ("cc", *flags, "-c", FW / "src" / "felucca.c", "-o", OUT / "felucca.o"))
    (OUT / "fm1_cpu1.o").unlink(missing_ok=True)
    tc_all(("cc", "-c", hal_file("crt0.S"), "-o", OUT / "crt0.o"),
           ("cc", "-c", hal_file("fm1_vec.S"), "-o", OUT / "fm1_vec.o"),
           ("cc", "-c", hal_file("fm1_isr.S"), "-o", OUT / "fm1_isr.o"),
           *([("cc", "-c", hal_file("fm1_cpu1.S"), "-o", OUT / "fm1_cpu1.o")] if CPU2 else []),
           cmain)
    if size:
        subprocess.run([sys.executable, SRC / "tools" / "size_fns.py", OUT / "felucca.ll", OUT / "felucca_size.ll"],
                       check=True)
        tc("cc", *[f for f in flags if not f.startswith(("-I", "-D", "-W"))], "-c",
           OUT / "felucca_size.ll", "-o", OUT / "felucca.o")
    elf = OUT / "felucca.elf"
    style_ld()
    tc("pi32v2/bin/ld", "-T", OUT / "app.ld", OUT / "crt0.o", OUT / "fm1_vec.o", OUT / "fm1_isr.o",
       *([OUT / "fm1_cpu1.o"] if CPU2 else []), OUT / "felucca.o", "-o", elf)
    for sect in ("text.bin", "data.bin", "ramtext.bin", "c1text.bin"):   # (c1text.bin: before the BSP, its own section)
        (OUT / sect).unlink(missing_ok=True)
    *_, syms, dis, rt = tc_all(("common/bin/objcopy", "-O", "binary", "-j", ".text", elf, OUT / "text.bin"),
                               ("common/bin/objcopy", "-O", "binary", "-j", ".data", elf, OUT / "data.bin"),
                               ("common/bin/objcopy", "-O", "binary", "-j", ".ram_text", elf, OUT / "ramtext.bin"),
                               ("common/bin/objdump", "-t", elf),
                               ("common/bin/objdump", "-d", elf),
                               ("common/bin/objdump", "-d", *(["--mcpu=r3"] if FPU else []), "-j", ".ram_text", elf))
    # (FM-1 SK, Nov 30: with the FPU the RAM code is read with its float instructions known: without --mcpu=r3 the
    # disassembler takes the second half of one for a "call", and the check below would see calls that are not there)
    (OUT / "felucca.dis").write_text(dis)

    def symv(name):
        return int(re.search(r"^([0-9a-f]+) .*\s" + name + r"$", syms, re.M).group(1), 16)
    img = bytearray((OUT / "text.bin").read_bytes())
    # .ram_text (with .c1_text in it) and .data follow .text at their load addresses; main copies them by words
    for sect, lname in (("ramtext.bin", "_rt_load"), ("data.bin", "_data_load")):
        load = symv(lname)
        if load % 4:
            raise SystemExit(f"{lname} {load:#x} is not word aligned")
        blob = (OUT / sect).read_bytes() if (OUT / sect).exists() else b""
        if blob:
            if load - APP_XIP < len(img):
                raise SystemExit(f"{lname} overlaps the image")
            img += b"\xff" * (load - APP_XIP - len(img))
            img += blob
    img += b"\xff" * (-len(img) % 4)
    (OUT / "felucca.bin").write_bytes(img)
    return bytes(img), syms, dis, rt


def symv_in(syms, name):
    m = re.search(r"^([0-9a-f]+) .*\s" + name + r"$", syms, re.M)
    return int(m.group(1), 16) if m else 0


def check(img, syms, dis, rt):
    errors, notes = [], []
    m = re.search(r"^([0-9a-f]+) .*\s_start$", syms, re.M)
    if not m or int(m.group(1), 16) != APP_XIP:
        errors.append(f"_start is not at {APP_XIP:#x}")
    if img[:4] != bytes.fromhex("04818000"):
        errors.append(f"image starts with {img[:4].hex()}, not the entry stub")
    # RAM code runs with the flash off: no calls into XIP. The second core's waiting loop (.c1_text, linked into
    # .ram_text between _c1_start and _c1_end: one PC-limit window) calls only its job, through the pointer core 0
    # handed it (a register: "call rN")
    rt_calls, c1_calls, c1_insns, rt_insns = [], [], 0, 0
    c1_lo = symv_in(syms, "_c1_start")
    c1_hi = symv_in(syms, "_c1_end")
    # (Hyperlands, Dec 10) .ram_audio, in .ram_text between _ra_start and _ra_end: the per-part render path (core.h
    # OW_RA), which calls (the engines, its helpers); the audio never runs while the flash is off, so it is not held
    # to the no-calls rule. Its calls stay within the RAM or go through pointers (the linker's reach does the rest)
    ra_lo = symv_in(syms, "_ra_start")
    ra_hi = symv_in(syms, "_ra_end")
    for ln in rt.splitlines():
        mm = LINE.match(ln)
        if not mm:
            continue
        if ra_lo <= int(mm.group(1), 16) < ra_hi:
            continue
        if c1_lo <= int(mm.group(1), 16) < c1_hi:
            c1_insns += 1
            if re.search(r"\bcall\b", ln) and not re.search(r"\bcall\s+r\d+\b", ln):
                c1_calls.append(ln.strip())
        else:
            rt_insns += 1
            if re.search(r"\bcall\b", ln):
                rt_calls.append(ln.strip())
    if rt_calls:
        errors.append(f".ram_text contains calls: {rt_calls[:3]}")
    else:
        notes.append(f".ram_text: {rt_insns} insns, no calls")
    c1_syms = re.findall(r"\s(fm1_cpu1_(?!stop)\w+)$", syms, re.M)
    if not CPU2:                    # FELUCCA_CPU2=0: nothing of the second core (no stack, waiting loop, mailbox)
        if c1_insns or c1_syms:
            errors.append(f"FELUCCA_CPU2=0 build holds second-core code or data: {sorted(set(c1_syms))[:4]}")
        else:
            notes.append("one core: no second-core code, stack or mailbox")
    elif c1_calls:
        errors.append(f".c1_text calls other than its job: {c1_calls[:3]}")
    elif not c1_insns:
        errors.append(".c1_text: the second core's waiting loop is missing (firmware/bsp/chip/fm1_cpu1.h fm1_cpu1_main)")
    else:
        notes.append(f".c1_text: {c1_insns} insns, only its job called")
    for ln in dis.splitlines():     # nothing may call or load an address in the chip ROM
        mm = LINE.match(ln)
        if not mm:
            continue
        for v in re.findall(r"= (-?\d+) <|call -?\d+ <[^:>]*: ([0-9a-f]+) >", mm.group(3)):
            val = (int(v[0]) & 0xFFFFFFFF) if v[0] else int(v[1], 16) & 0xFFFFFFFF
            if 0xFFC00000 <= val < 0xFFD00000:
                errors.append(f"reference to ROM address {val:#010x}")
    if len(img) > APP_SLOT:
        errors.append(f"image {len(img)} B exceeds the app slot")

    def sym(name):
        mm = re.search(r"^([0-9a-f]+) .*\s" + name + r"$", syms, re.M)
        return int(mm.group(1), 16) if mm else 0
    region = ld_regions()
    ram_org, ram_len = region["RAM"]
    pool_len = region["POOL"][1]
    bss = sym("_bss_end") - ram_org
    pool = sym("_pool_end") - sym("_pool_start")
    notes.append(f"image {len(img)} B; RAM .data+.bss {bss} B of {ram_len}; pool {pool} B of {pool_len}")
    if region["RAM"][0] + ram_len != region["POOL"][0]:
        errors.append("app.ld: POOL does not start where RAM ends")
    if ram_len - bss < 4096:                      # keep >= 4 KiB of .bss spare (state the audio side touches)
        errors.append(f"RAM headroom {ram_len - bss} B < 4096 B")
    if pool_len - pool < 8192:                    # keep >= 8 KiB of the pool spare
        errors.append(f"pool headroom {pool_len - pool} B < 8192 B")
    return errors, notes


# Every hardware register access lives in hal/. In src/, engines/src/ and loader/ (comments stripped):
#  - no volatile pointer cast, except of a C object's address (`*(volatile T *)&x`: a read-once
#    of a RAM flag shared with an ISR, e.g. usb.c ota_wire_send);
#  - no literal in a register or reserved window (core SFRs 0x10000-0x13FFF, SFC 0x40000-0x43FFF,
#    GPIO/IOMAP 0x50000-0x51FFF, CPU 0x1EE0000-0x1EEFFFF, RAM top 0x01C7F000- (boot info,
#    mailbox, vectors), XIP 0x02000000-0x020FFFFF);
#  - no inline asm, except the empty compiler barrier RING_PUBLISH() (emits no instruction);
#  - no HAL register macro (a hal/ #define that is, or expands to, a volatile access).
# Linker symbols (_bss_start[], _rt_load[], ...) are plain C objects and pass.
MMIO_LIT = re.compile(r"\b0x0*(1[0-3][0-9a-f]{3}|4[0-3][0-9a-f]{3}|5[01][0-9a-f]{3}|1ee[0-9a-f]{4}|"
                      r"1c7f[0-9a-f]{3}|20[0-9a-f]{5})u?l?\b", re.I)
MMIO_CAST = re.compile(r"\(\s*(?:const\s+)?volatile\b[^()]*\*\s*\)(?!\s*&)")
MMIO_ASM = re.compile(r"\b(?:__asm__|asm)\b(?!\s+volatile\s*\(\s*\"\"\s*:::\s*\"memory\"\s*\))")


def mmio_check():
    def strip(s):
        s = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), s, flags=re.S)
        return re.sub(r"//[^\n]*", "", s)
    defs = {}
    for h in sorted(h for d in HAL_DIRS for h in d.glob("*.h")):
        for m in re.finditer(r"^#define\s+(\w+)(?:\([^)]*\))?\s+(.*)$", strip(h.read_text()), re.M):
            defs[m.group(1)] = m.group(2)
    regs = {n for n, b in defs.items() if re.search(r"\bvolatile\b", b)}
    while True:                                   # macros built on register macros (FM1_WR_LIMIT_H -> FM1_X2)
        more = {n for n, b in defs.items() if n not in regs and set(re.findall(r"\w+", b)) & regs}
        if not more:
            break
        regs |= more
    errors = []
    for f in sorted([*(FW / "src").glob("*.[ch]"), *(FW / "engines" / "src").glob("*.[ch]"),
                     *(FW / "loader").glob("*.c")]):
        for no, ln in enumerate(strip(f.read_text()).splitlines(), 1):
            where = f"{f.relative_to(FW)}:{no}"
            for rx, what in ((MMIO_LIT, "register/window address"), (MMIO_CAST, "volatile pointer cast"),
                             (MMIO_ASM, "inline asm")):
                m = rx.search(ln)
                if m:
                    errors.append(f"{where}: {what} outside hal/ ({m.group(0).strip()}); add a hal/ helper")
            used = set(re.findall(r"\b[A-Z_][A-Z0-9_]*\b", ln)) & regs
            if used:
                errors.append(f"{where}: HAL register macro {sorted(used)[0]} outside hal/; use a hal/ helper")
    return errors


def main():
    global PRODUCT, VERSION
    ap = argparse.ArgumentParser()
    ap.add_argument("--release", metavar="X.Y", help="release build: the style's own number (site.json), version string vX.Y")
    ap.add_argument("--sdk", type=Path, help="JieLi AC79 SDK checkout (default: $AC79_SDK)")
    a = ap.parse_args()
    stem = f"felucca-smk37{SMK_SFX}" if SMK else "felucca"
    name = f"{stem}.fwsc"
    if a.release:                   # one digit each
        m = re.fullmatch(r"(\d)\.(\d)(?:\.\d){0,2}(-[A-Za-z0-9]+)?", a.release)
        if not m:
            raise SystemExit(f"--release {a.release}: use X.Y, X.Y.Z, X.Y.Z.W or X.Y-suffix, one digit each")
        if SMK and not re.fullmatch(SMK_NAME + r"_9\d\d", RELEASE_PRODUCT or ""):
            raise SystemExit(f"a release for the {SMK_NAME} needs its number, \"{SMK_NAME}_9NN\", in the style's site.json")
        if not SMK and not re.fullmatch(r"FM-1_\d{4}", RELEASE_PRODUCT or ""):
            raise SystemExit("a release needs this firmware's own number: \"number\": \"FM-1_NNNN\" in the style's site.json")
        PRODUCT = RELEASE_PRODUCT
        VERSION = "v" + a.release.lower()      # e.g. v1.0, v1.1-rc1
        name = f"{stem}-{a.release}.fwsc"
    if not (FW / "engines" / "src" / "felucca_engine.h").exists():
        raise SystemExit("firmware/engines is empty: the Felucca-Engines submodule "
                         "(git submodule update --init, or clone with --recurse-submodules)")
    if not (BSP / "chip" / "fm1_cc.h").exists():
        raise SystemExit(f"firmware/{BSP.name} is empty: the felucca-bsp submodule "
                         "(git submodule update --init, or clone with --recurse-submodules)")
    fm1pkg_make.SDK = a.sdk
    for rel, sha in SDK_SHA256.items():          # fail early without the SDK
        if hashlib.sha256(fm1pkg_make.sdk_file(rel)).hexdigest() != sha:
            print(f"warning: SDK {rel} differs from AC79NN_SDK_V1.2.1; the package will not match the reference")
    OUT.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(2) as ex:
        gen, ldr = ex.submit(generate), ex.submit(build_loader)
        gen.result()
        ota = ldr.result()
    img, syms, dis, rt = build_app()
    errors, notes = check(img, syms, dis, rt)
    hal_err = mmio_check()
    errors += hal_err
    if not hal_err:
        notes.append("register access: hal/ only (src/, engines/src/, loader/ clean)")
    for n in notes:
        print("  ok   ", n)
    for e in errors:
        print("  FAIL ", e)
    if errors:
        raise SystemExit("build: checks failed")
    pkg = fm1pkg_make.ufw(fm1pkg_make.flash_image(img, fm1pkg_make.KEY, BOARD), ota, PRODUCT)
    (OUT / name).write_bytes(pkg)
    att = SRC / "assets" / "samples-cc0" / "ATTRIBUTION.txt"
    if att.exists():
        shutil.copy(att, OUT / "ATTRIBUTION.txt")
    print(f"app      {OUT / 'felucca.bin'}  {len(img)} B")
    print(f"loader   {LDR / 'ota.bin'}  {len(ota)} B")
    print(f"package  {OUT / name}  {len(pkg)} B, identity {PRODUCT}")
    if a.release:                   # what a release carries: the package, the app and every licence they need
        rel = OUT / f"release-{a.release}"
        shutil.rmtree(rel, ignore_errors=True)
        (rel / "LICENSES").mkdir(parents=True)
        app = f"{stem}-{a.release}-app.bin"
        (rel / name).write_bytes(pkg)
        (rel / app).write_bytes(img)
        (rel / "SHA256SUMS").write_text("".join(f"{hashlib.sha256(b).hexdigest()}  {n}\n"
                                                for n, b in ((name, pkg), (app, bytes(img)))))
        for f in sorted((SRC / "LICENSES").glob("*.txt")):
            shutil.copy(f, rel / "LICENSES" / f.name)
        if not (rel / "LICENSES" / "MIT-Felucca-Engines.txt").exists():     # ANALOG LOFI TRIO WHEEL NOISE PHASE (engines/)
            raise SystemExit("release: LICENSES/MIT-Felucca-Engines.txt is missing")
        if not (rel / "LICENSES" / "MPL-2.0-felucca-bsp.txt").exists():     # the hardware layer (bsp/)
            raise SystemExit("release: LICENSES/MPL-2.0-felucca-bsp.txt is missing")
        shutil.copy(BSP / "NOTICE", rel / "LICENSES" / "NOTICE-felucca-bsp.txt")   # its authors and origins
        for doc in ("LICENSE", "LICENSING.md"):
            shutil.copy(SRC / doc, rel / doc)
        if att.exists():
            shutil.copy(att, rel / "ATTRIBUTION.txt")
        print(f"release  {rel}/")
    return 0


if __name__ == "__main__":
    sys.exit(main())
