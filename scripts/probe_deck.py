#!/usr/bin/env python3
"""Mafia III: Definitive Edition - read-only install probe (step A of the research).

Runs on SteamOS / Linux / Windows with stock Python 3 (no extra packages).
It only READS files. It changes nothing in the game, Steam or the system.

Usage:
    python3 probe_deck.py                 # auto-detect the Steam library
    python3 probe_deck.py /path/to/game   # or point it at the game folder

Output: m3_probe_report.txt next to this script (home directory and user name
are redacted). No account ids, saves or launch options are read.
"""
import hashlib
import math
import mmap
import os
import re
import struct
import sys
from collections import Counter

APP_ID = "360430"
PROBE_VERSION = "0.2"

# x64 names the Ultimate ASI Loader can be installed as (from its readme).
LOADER_NAMES = {
    "d3d9.dll", "d3d10.dll", "d3d11.dll", "d3d12.dll", "dxgi.dll", "dinput8.dll",
    "dsound.dll", "version.dll", "wininet.dll", "winmm.dll", "winhttp.dll",
    "binkw64.dll", "bink2w64.dll", "xinput1_1.dll", "xinput1_2.dll",
    "xinput1_3.dll", "xinput1_4.dll", "xinput9_1_0.dll", "xinputuap.dll",
}

SKIP_DIRS = {"_commonredist", "redist", "directx", "vcredist"}

# Strings worth knowing about: (label, lowercase keywords, charset used to widen a hit,
# max unique). Keywords are found with plain substring search on a lowercased chunk
# (fast even on a 500 MB executable) and each hit is then widened by hand.
IDENT = frozenset(b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")
PRINTABLE = frozenset(range(0x20, 0x7F))
STRING_PROBES = [
    ("Steam Input / Controller API names",
     [b"actionorigin", b"actionset", b"digitalaction", b"analogaction",
      b"getconnectedcontrollers", b"inputtypeforhandle", b"glyphfor",
      b"showbindingpanel", b"controllerhandle", b"inputhandle"], IDENT, 150),
    ("Strings mentioning glyphs", [b"glyph"], PRINTABLE, 150),
    ("Strings mentioning Steam controller / Deck / Steam Input",
     [b"steamcontroller", b"steam_controller", b"steam controller", b"steamdeck",
      b"steam_deck", b"steam deck", b"steaminput", b"steam_input", b"steam input",
      b"steampad"], PRINTABLE, 150),
    ("XInput / DirectInput / GameInput references",
     [b"xinput", b"directinput", b"gameinput"], IDENT | frozenset(b"."), 80),
    ("Input module references", [b"inputmodule"], PRINTABLE, 60),
    ("Button icon naming candidates",
     [b"button_icon", b"buttonicon", b"pad_icon", b"padicon", b"xbox360", b"xbox_360",
      b"xboxone", b"xbox_one", b"dualshock", b"ps4_"], PRINTABLE, 150),
]
VERSION_RX = [re.compile(rb"Steam[A-Za-z]{2,24}\d{3}"),
              re.compile(rb"STEAM[A-Z_]{2,40}_INTERFACE_VERSION\d{3}")]
UTF16_KEYWORDS = ["glyph", "steamcontroller", "steaminput", "xinput", "inputmodule"]
CHUNK = 32 << 20
OVERLAP = 512


def say(msg, end="\n"):
    """Progress on the terminal (not part of the report)."""
    sys.stdout.write(msg + end)
    sys.stdout.flush()


HOME = os.path.expanduser("~")
USER = os.path.basename(HOME) if HOME not in ("", "/") else ""


def redact(text):
    text = str(text)
    if HOME and HOME not in ("/", "\\"):
        text = text.replace(HOME, "~")
    if USER and len(USER) > 2:
        text = re.sub(r"(/run/media/)" + re.escape(USER), r"\1<user>", text)
        text = re.sub(r"(?i)([\\/]Users[\\/])" + re.escape(USER), r"\1<user>", text)
    return text


class Report:
    def __init__(self):
        self.lines = []

    def h(self, title):
        self.lines += ["", "=" * 72, title, "=" * 72]

    def p(self, text=""):
        self.lines.append(redact(text))

    def text(self):
        return "\n".join(self.lines) + "\n"


# --------------------------------------------------------------------------
# Steam library discovery
# --------------------------------------------------------------------------
def steam_roots():
    cands = [
        "~/.local/share/Steam", "~/.steam/steam", "~/.steam/root",
        "~/.var/app/com.valvesoftware.Steam/.local/share/Steam",
        "~/.var/app/com.valvesoftware.Steam/data/Steam",
        r"C:\Program Files (x86)\Steam", r"C:\Program Files\Steam",
    ]
    seen, out = set(), []
    for c in cands:
        p = os.path.realpath(os.path.expanduser(c))
        if os.path.isdir(p) and p not in seen:
            seen.add(p)
            out.append(p)
    return out


def library_paths():
    libs, seen = [], set()

    def add(p):
        rp = os.path.realpath(p)
        if rp not in seen and os.path.isdir(os.path.join(rp, "steamapps")):
            seen.add(rp)
            libs.append(rp)

    for root in steam_roots():
        add(root)
        vdf = os.path.join(root, "steamapps", "libraryfolders.vdf")
        try:
            with open(vdf, "r", encoding="utf-8", errors="replace") as f:
                data = f.read()
        except OSError:
            continue
        for m in re.finditer(r'"path"\s+"([^"]+)"', data):
            add(m.group(1).replace("\\\\", "\\"))
    return libs


def read_manifest(lib):
    path = os.path.join(lib, "steamapps", "appmanifest_%s.acf" % APP_ID)
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            data = f.read()
    except OSError:
        return None
    out = {"manifest": path, "library": lib}
    for key in ("installdir", "buildid", "name", "TargetBuildID"):
        m = re.search(r'"%s"\s+"([^"]*)"' % key, data)
        if m:
            out[key] = m.group(1)
    m = re.search(r'"UserConfig"\s*\{([^}]*)\}', data)
    if m:
        b = re.search(r'"(?:BetaKey|betakey)"\s+"([^"]*)"', m.group(1))
        if b:
            out["beta"] = b.group(1)
    return out


# --------------------------------------------------------------------------
# Minimal PE (PE32+ / PE32) reader
# --------------------------------------------------------------------------
class PE:
    def __init__(self, mm):
        self.mm = mm
        self.ok = False
        self.err = ""
        self.sections = []
        try:
            self._parse()
            self.ok = True
        except Exception as e:  # malformed / packed / not a PE
            self.err = "%s: %s" % (type(e).__name__, e)

    def _parse(self):
        mm = self.mm
        if mm[:2] != b"MZ":
            raise ValueError("no MZ header")
        pe = struct.unpack_from("<I", mm, 0x3C)[0]
        if mm[pe:pe + 4] != b"PE\0\0":
            raise ValueError("no PE signature")
        (self.machine, nsec, self.timestamp, _, _, optsize,
         self.characteristics) = struct.unpack_from("<HHIIIHH", mm, pe + 4)
        opt = pe + 24
        magic = struct.unpack_from("<H", mm, opt)[0]
        self.pe64 = magic == 0x20B
        if magic not in (0x10B, 0x20B):
            raise ValueError("unknown optional header magic %#x" % magic)
        self.entry = struct.unpack_from("<I", mm, opt + 16)[0]
        if self.pe64:
            self.image_base = struct.unpack_from("<Q", mm, opt + 24)[0]
            ddir = opt + 112
        else:
            self.image_base = struct.unpack_from("<I", mm, opt + 28)[0]
            ddir = opt + 96
        ndirs = min(struct.unpack_from("<I", mm, ddir - 4)[0], 16)
        self.dirs = [struct.unpack_from("<II", mm, ddir + 8 * i) for i in range(ndirs)]
        sec = opt + optsize
        for i in range(nsec):
            name, vsize, va, rsize, rptr = struct.unpack_from("<8sIIII", mm, sec + 40 * i)
            chars = struct.unpack_from("<I", mm, sec + 40 * i + 36)[0]
            self.sections.append({
                "name": name.rstrip(b"\0").decode("latin-1"),
                "vsize": vsize, "va": va, "rsize": rsize, "rptr": rptr, "chars": chars,
            })

    def off(self, rva):
        for s in self.sections:
            if s["va"] <= rva < s["va"] + max(s["vsize"], s["rsize"]):
                o = rva - s["va"]
                if o >= s["rsize"]:
                    return None
                return s["rptr"] + o
        return None

    def cstr(self, rva, limit=512):
        o = self.off(rva)
        if o is None:
            return None
        end = self.mm.find(b"\0", o, o + limit)
        if end < 0:
            return None
        return self.mm[o:end].decode("latin-1")

    def _thunks(self, rva, limit=20000):
        names = []
        o = self.off(rva)
        if o is None:
            return names
        size, fmt, flag = (8, "<Q", 1 << 63) if self.pe64 else (4, "<I", 1 << 31)
        for i in range(limit):
            v = struct.unpack_from(fmt, self.mm, o + i * size)[0]
            if v == 0:
                break
            if v & flag:
                names.append("#%d" % (v & 0xFFFF))
            else:
                n = self.cstr((v & 0x7FFFFFFF) + 2)
                names.append(n if n is not None else "?")
        return names

    def imports(self):
        out = []
        if len(self.dirs) > 1 and self.dirs[1][0]:
            o = self.off(self.dirs[1][0])
            for i in range(4096):
                if o is None:
                    break
                oft, _, _, name, ft = struct.unpack_from("<IIIII", self.mm, o + 20 * i)
                if not (oft or name or ft):
                    break
                out.append((self.cstr(name) or "?", self._thunks(oft or ft), False))
        try:
            self._delay_imports(out)
        except Exception:  # keep the normal imports even if this table is odd
            pass
        return out

    def _delay_imports(self, out):
        if len(self.dirs) > 13 and self.dirs[13][0]:
            o = self.off(self.dirs[13][0])
            for i in range(4096):
                if o is None:
                    break
                attrs, name, _, _, int_rva = struct.unpack_from("<IIIII", self.mm, o + 32 * i)
                if not (name or int_rva):
                    break
                if not attrs & 1:  # old style: VAs instead of RVAs
                    name = (name - self.image_base) & 0xFFFFFFFF
                    int_rva = (int_rva - self.image_base) & 0xFFFFFFFF
                out.append((self.cstr(name) or "?", self._thunks(int_rva), True))

    def exports(self):
        if not self.dirs or not self.dirs[0][0]:
            return None, []
        o = self.off(self.dirs[0][0])
        if o is None:
            return None, []
        name_rva = struct.unpack_from("<I", self.mm, o + 12)[0]
        nnames, _, names_rva = struct.unpack_from("<III", self.mm, o + 24)
        no = self.off(names_rva)
        names = []
        if no is not None:
            for i in range(min(nnames, 50000)):
                n = self.cstr(struct.unpack_from("<I", self.mm, no + 4 * i)[0])
                if n:
                    names.append(n)
        return self.cstr(name_rva), names


def entropy(mm, start, size, cap=8 << 20):
    size = min(size, cap, max(0, len(mm) - start))
    if size <= 0:
        return 0.0
    counts = Counter(mm[start:start + size])
    return -sum(c / size * math.log2(c / size) for c in counts.values())


def sha256_of(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def version_strings(mm):
    """Pull FileVersion / ProductVersion etc. out of VS_VERSION_INFO (UTF-16)."""
    out = {}
    for key in ("FileVersion", "ProductVersion", "ProductName", "OriginalFilename",
                "CompanyName"):
        needle = key.encode("utf-16-le") + b"\0\0"
        i = mm.find(needle)
        if i < 0:
            continue
        j = i + len(needle)
        while j < len(mm) - 1 and mm[j:j + 2] == b"\0\0" and j < i + len(needle) + 8:
            j += 2
        end = mm.find(b"\0\0\0", j, j + 400)
        if end < 0:
            continue
        if (end - j) % 2:
            end += 1
        try:
            val = mm[j:end].decode("utf-16-le").strip()
        except UnicodeDecodeError:
            continue
        if val and val.isprintable():
            out[key] = val
    return out


def widen(mm, start, end, charset, span=48):
    lo = start
    while lo > 0 and start - lo < span and mm[lo - 1] in charset:
        lo -= 1
    hi = end
    while hi < len(mm) and hi - end < span and mm[hi] in charset:
        hi += 1
    return mm[lo:hi]


def scan_strings(mm, rep, label=""):
    total = len(mm)
    versions = Counter()
    hits = [Counter() for _ in STRING_PROBES]
    wide = Counter()
    wide_kw = [(kw, kw.encode("utf-16-le")) for kw in UTF16_KEYWORDS]
    pos = 0
    while pos < total:
        say("\r   scanning strings %s: %3d%%" % (label, pos * 100 // total), end="")
        data = mm[pos:pos + CHUNK + OVERLAP]
        own = CHUNK if pos + CHUNK < total else len(data)  # hits past this belong to the next chunk
        for rx in VERSION_RX:
            for m in rx.finditer(data):
                if m.start() < own:
                    versions[m.group(0)] += 1
        low = data.lower()
        for (_, kws, charset, cap), found in zip(STRING_PROBES, hits):
            for kw in kws:
                i = low.find(kw)
                while 0 <= i < own and len(found) < cap * 4:
                    found[widen(mm, pos + i, pos + i + len(kw), charset)] += 1
                    i = low.find(kw, i + 1)
        for kw, enc in wide_kw:
            i = low.find(enc)
            while 0 <= i < own:
                wide[kw] += 1
                i = low.find(enc, i + 2)
        del data, low
        pos += CHUNK
    say("\r   scanning strings %s: 100%%" % label)

    def dump(title, found, cap):
        rep.p("")
        rep.p("-- %s: %d unique%s" % (title, len(found), " (truncated)" if len(found) > cap else ""))
        for s, n in sorted(found.items())[:cap]:
            rep.p("   %s%s" % (s.decode("latin-1").strip(), "  (x%d)" % n if n > 1 else ""))

    dump("Steam interface version strings", versions, 80)
    for (title, _, _, cap), found in zip(STRING_PROBES, hits):
        dump(title, found, cap)
    rep.p("")
    rep.p("-- UTF-16 keyword counts (case-insensitive)")
    for kw in UTF16_KEYWORDS:
        rep.p("   %-16s %d" % (kw, wide[kw]))


def analyse_pe(path, rep, deep):
    size = os.path.getsize(path)
    say(" - %s (%.0f MB): hashing and reading headers..." % (os.path.basename(path), size / 1e6))
    rep.p("file:    %s" % path)
    rep.p("size:    %d bytes" % size)
    rep.p("sha256:  %s" % sha256_of(path))
    if size == 0:
        rep.p("(empty file)")
        return set()
    imported = set()
    with open(path, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as mm:
        pe = PE(mm)
        if not pe.sections:
            rep.p("PE parse failed: %s" % pe.err)
            return imported
        arch = {0x8664: "x64 (AMD64)", 0x14C: "x86 (32-bit)", 0xAA64: "ARM64"}.get(
            pe.machine, "machine %#x" % pe.machine)
        rep.p("arch:    %s, %s" % (arch, "PE32+" if pe.pe64 else "PE32"))
        rep.p("linked:  timestamp %#x, image base %#x, entry RVA %#x" % (
            pe.timestamp, pe.image_base, pe.entry))
        for k, v in version_strings(mm).items():
            rep.p("%-18s%s" % (k + ":", v))
        if not pe.ok:
            rep.p("PE parse incomplete: %s" % pe.err)
        rep.p("")
        rep.p("sections (entropy near 8.0 in code = packed/encrypted):")
        for s in pe.sections:
            ent = entropy(mm, s["rptr"], s["rsize"])
            flags = "".join(c for c, bit in (("X", 0x20000000), ("R", 0x40000000),
                                             ("W", 0x80000000)) if s["chars"] & bit)
            entry_here = s["va"] <= pe.entry < s["va"] + max(s["vsize"], 1)
            rep.p("   %-9s va=%#010x vsize=%#010x raw=%#010x %-3s entropy=%.2f%s" % (
                s["name"], s["va"], s["vsize"], s["rsize"], flags, ent,
                "  <- entry point" if entry_here else ""))
        try:
            imps = pe.imports()
        except Exception as e:
            imps = []
            rep.p("import table unreadable: %s" % e)
        rep.p("")
        rep.p("imports (%d DLLs):" % len(imps))
        for dll, names, delayed in imps:
            low = dll.lower()
            imported.add(low)
            tags = []
            if delayed:
                tags.append("delay-load")
            if low in LOADER_NAMES:
                tags.append("ASI-loader candidate")
            rep.p("   %-28s %4d functions%s" % (
                dll, len(names), "  [" + ", ".join(tags) + "]" if tags else ""))
            interesting = ("steam" in low or "xinput" in low or "dinput" in low
                           or "gameinput" in low or low in ("winmm.dll", "version.dll"))
            if interesting:
                for n in names[:400]:
                    rep.p("        %s" % n)
        try:
            exp_name, exps = pe.exports()
        except Exception as e:
            exp_name, exps = None, []
            rep.p("export table unreadable: %s" % e)
        if exps:
            rep.p("")
            rep.p("exports: %d (module name %s)" % (len(exps), exp_name))
            if deep:
                keep = [n for n in exps if re.search(
                    r"Controller|Input|SteamInternal_|SteamAPI_Init|SteamClient$|"
                    r"GetHSteam|ManualDispatch", n)]
                rep.p("   Steam Input / Controller related: %d" % len(keep))
                for n in keep[:600]:
                    rep.p("        %s" % n)
        if deep:
            scan_strings(mm, rep, os.path.basename(path))
    return imported


# --------------------------------------------------------------------------
# Game folder survey
# --------------------------------------------------------------------------
def survey(game, rep):
    exes, dlls, notable = [], [], []
    total_files = 0
    name_rx = re.compile(r"inputmodule|\.pf$|\.asi$|glyph|controller|steam_appid|"
                         r"steam_input|gamepad|\.vdf$", re.I)
    for root, dirs, files in os.walk(game):
        dirs[:] = [d for d in dirs if d.lower() not in SKIP_DIRS]
        depth = os.path.relpath(root, game).count(os.sep) + (0 if root == game else 1)
        for fn in files:
            total_files += 1
            full = os.path.join(root, fn)
            low = fn.lower()
            if low.endswith(".exe") and depth <= 2:
                exes.append(full)
            elif low.endswith(".dll") and depth <= 2:
                dlls.append(full)
            if name_rx.search(fn) and len(notable) < 300:
                notable.append(full)

    def rel(p):
        return os.path.relpath(p, game)

    def fsize(p):
        try:
            return os.path.getsize(p)
        except OSError:
            return -1

    rep.p("files (redist folders skipped): %d" % total_files)
    rep.p("")
    rep.p("top-level entries:")
    for fn in sorted(os.listdir(game)):
        full = os.path.join(game, fn)
        rep.p("   %-48s %s" % (fn + ("/" if os.path.isdir(full) else ""),
                               "" if os.path.isdir(full) else "%d" % fsize(full)))
    rep.p("")
    rep.p("executables (depth <= 2):")
    for p in sorted(exes):
        rep.p("   %-60s %d" % (rel(p), fsize(p)))
    rep.p("")
    rep.p("DLLs (depth <= 2):")
    for p in sorted(dlls):
        tag = "  [ASI-loader name already present!]" if os.path.basename(p).lower() in LOADER_NAMES else ""
        rep.p("   %-60s %d%s" % (rel(p), fsize(p), tag))
    rep.p("")
    rep.p("files with input/glyph-related names:")
    for p in sorted(notable):
        rep.p("   %-60s %d" % (rel(p), fsize(p)))
    return exes, dlls


def environment(rep, manifest):
    rep.p("probe version: %s" % PROBE_VERSION)
    rep.p("python:        %s on %s" % (sys.version.split()[0], sys.platform))
    try:
        with open("/etc/os-release", "r", encoding="utf-8", errors="replace") as f:
            for line in f:
                if line.split("=")[0] in ("NAME", "VERSION_ID", "BUILD_ID", "VARIANT_ID"):
                    rep.p("os-release:    %s" % line.strip())
    except OSError:
        pass
    try:
        with open("/sys/devices/virtual/dmi/id/product_name", "r") as f:
            rep.p("device:        %s" % f.read().strip())
    except OSError:
        pass
    if manifest:
        compat = os.path.join(manifest["library"], "steamapps", "compatdata", APP_ID)
        for fn in ("version", "config_info"):
            try:
                with open(os.path.join(compat, fn), "r", encoding="utf-8", errors="replace") as f:
                    first = f.readline().strip()
                rep.p("proton %-12s %s" % (fn + ":", first))
            except OSError:
                pass


def main():
    rep = Report()
    manifest, game = None, None
    if len(sys.argv) > 1:
        game = os.path.realpath(os.path.expanduser(sys.argv[1]))
        if not os.path.isdir(game):
            print("Not a folder: %s" % game)
            return 2
        lib = os.path.dirname(os.path.dirname(os.path.dirname(game)))
        manifest = read_manifest(lib)
    else:
        for lib in library_paths():
            manifest = read_manifest(lib)
            if manifest and manifest.get("installdir"):
                cand = os.path.join(lib, "steamapps", "common", manifest["installdir"])
                if os.path.isdir(cand):
                    game = cand
                    break
            manifest = None
    if not game:
        print("Mafia III (app %s) not found in any Steam library.\n"
              "Run again with the game folder, e.g.:\n"
              "  python3 probe_deck.py \"/path/to/steamapps/common/<game folder>\"" % APP_ID)
        return 1

    say("Probe %s. Game folder found: %s" % (PROBE_VERSION, redact(game)))
    say("Listing game files...")
    rep.h("ENVIRONMENT")
    environment(rep, manifest)
    rep.h("INSTALL")
    rep.p("game folder: %s" % game)
    if manifest:
        for k in ("name", "installdir", "buildid", "TargetBuildID", "beta"):
            if k in manifest:
                rep.p("%-12s %s" % (k + ":", manifest[k]))
    else:
        rep.p("appmanifest_%s.acf not found next to this folder (BuildID unknown)" % APP_ID)
    exes, dlls = survey(game, rep)

    imported = set()
    for p in sorted(exes, key=os.path.getsize, reverse=True)[:6]:
        rep.h("EXE: %s" % os.path.relpath(p, game))
        try:
            imported |= analyse_pe(p, rep, deep=True)
        except Exception as e:
            rep.p("analysis failed: %s: %s" % (type(e).__name__, e))
    for p in sorted(dlls):
        if os.path.basename(p).lower().startswith("steam_api"):
            rep.h("DLL: %s" % os.path.relpath(p, game))
            try:
                analyse_pe(p, rep, deep=True)
            except Exception as e:
                rep.p("analysis failed: %s: %s" % (type(e).__name__, e))

    rep.h("ASI LOADER NAME CANDIDATES")
    cands = sorted(imported & LOADER_NAMES)
    present = {os.path.basename(p).lower() for p in dlls}
    if cands:
        for c in cands:
            rep.p("   %-18s imported by a game EXE%s" % (
                c, "  (a file with this name ALREADY exists in the game folder)"
                if c in present else ""))
    else:
        rep.p("   none of the loader names is statically imported by the analysed EXEs")

    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "m3_probe_report.txt")
    try:
        with open(out, "w", encoding="utf-8") as f:
            f.write(rep.text())
    except OSError:
        out = os.path.join(HOME, "m3_probe_report.txt")
        with open(out, "w", encoding="utf-8") as f:
            f.write(rep.text())
    print("Done. Report: %s (%d lines)" % (out, len(rep.lines)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
