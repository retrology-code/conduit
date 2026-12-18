#!/usr/bin/env python3
"""Survey Pipes screensaver binaries across Windows releases (pure Python, no pefile).

For each .scr: PE timestamp, machine, linker, sections, imports, VS_VERSIONINFO, string table,
dialog controls. For each separate-symbol .DBG: COFF function/data symbol names.
Usage: python3 -I tools/pe_survey.py <dir of extracted sspipes.scr files> > out.json
MIT licence. Reads Microsoft binaries for analysis only; prints names, not code."""
import json, os, struct, sys

MACH = {0x14c: "i386", 0x184: "Alpha", 0x166: "MIPS R4000", 0x1f0: "PowerPC"}


class PE:
    def __init__(self, data):
        self.d = data
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        assert data[pe:pe + 4] == b"PE\0\0"
        self.machine, nsec, self.ts, _, _, optsz, self.chars = struct.unpack_from("<HHIIIHH", data, pe + 4)
        opt = pe + 24
        magic = struct.unpack_from("<H", data, opt)[0]
        self.linker = "%d.%02d" % (data[opt + 2], data[opt + 3])
        self.image_base = struct.unpack_from("<I", data, opt + 28)[0]
        ddir = opt + (96 if magic == 0x10b else 112)
        self.dirs = [struct.unpack_from("<II", data, ddir + 8 * i) for i in range(16)]
        self.sections = []
        so = opt + optsz
        for i in range(nsec):
            name, vsize, va, rsize, raw = struct.unpack_from("<8sIIII", data, so + 40 * i)
            self.sections.append((name.rstrip(b"\0").decode("latin1"), va, vsize, raw, rsize))

    def off(self, rva):
        for _, va, vs, raw, rs in self.sections:
            if va <= rva < va + max(vs, rs):
                return raw + rva - va
        return None

    def cstr(self, rva):
        o = self.off(rva)
        e = self.d.index(b"\0", o)
        return self.d[o:e].decode("latin1")

    def imports(self):
        rva, size = self.dirs[1]
        out = {}
        if not rva:
            return out
        o = self.off(rva)
        while True:
            oft, _, _, name, ft = struct.unpack_from("<IIIII", self.d, o)
            if not name:
                break
            dll = self.cstr(name)
            names, t = [], self.off(oft or ft)
            while True:
                v = struct.unpack_from("<I", self.d, t)[0]
                if not v:
                    break
                names.append("#%d" % (v & 0xFFFF) if v & 0x80000000 else self.cstr(v + 2))
                t += 4
            out[dll] = names
            o += 20
        return out

    def resources(self):
        """{(type, name, lang): bytes}"""
        rva, size = self.dirs[2]
        if not rva:
            return {}
        base = self.off(rva)
        res = {}

        def name_of(v):
            if v & 0x80000000:
                o = base + (v & 0x7FFFFFFF)
                n = struct.unpack_from("<H", self.d, o)[0]
                return self.d[o + 2:o + 2 + 2 * n].decode("utf-16le")
            return v

        def walk(o, path):
            _, _, _, _, nn, ni = struct.unpack_from("<IIHHHH", self.d, o)
            for i in range(nn + ni):
                nv, ov = struct.unpack_from("<II", self.d, o + 16 + 8 * i)
                p = path + [name_of(nv)]
                if ov & 0x80000000:
                    walk(base + (ov & 0x7FFFFFFF), p)
                else:
                    drva, dsize = struct.unpack_from("<II", self.d, base + ov)
                    do = self.off(drva)
                    res[tuple(p)] = self.d[do:do + dsize]
        walk(base, [])
        return res


def wstr(b, o):
    e = o
    while b[e:e + 2] != b"\0\0":
        e += 2
    return b[o:e].decode("utf-16le"), e + 2


def sz_or_ord(b, o):
    if b[o:o + 2] == b"\xff\xff":
        return struct.unpack_from("<H", b, o + 2)[0], o + 4
    return wstr(b, o)


def dialog(b):
    ctrls = []
    ex = b[2:4] == b"\xff\xff"
    if ex:
        o = 26
        style = struct.unpack_from("<I", b, 12)[0]
        n = struct.unpack_from("<H", b, 16)[0]
    else:
        style = struct.unpack_from("<I", b, 0)[0]
        n = struct.unpack_from("<H", b, 8)[0]
        o = 18
    _, o = sz_or_ord(b, o)          # menu
    _, o = sz_or_ord(b, o)          # class
    title, o = wstr(b, o)
    if style & 0x40:                # DS_SETFONT
        o += 6 if ex else 2
        _, o = wstr(b, o)
    for _ in range(n):
        o = (o + 3) & ~3
        if ex:
            o += 24
            cid = struct.unpack_from("<I", b, o - 4)[0]
        else:
            o += 18
            cid = struct.unpack_from("<H", b, o - 2)[0]
        cls, o = sz_or_ord(b, o)
        txt, o = sz_or_ord(b, o)
        extra = struct.unpack_from("<H", b, o)[0]
        o += 2 + extra
        cname = {0x80: "Button", 0x81: "Edit", 0x82: "Static", 0x83: "ListBox", 0x84: "ScrollBar", 0x85: "ComboBox"}.get(cls, cls)
        ctrls.append([cid, cname, txt])
    return {"title": title, "controls": ctrls}


def strings(b, block):
    out, o = {}, 0
    for i in range(16):
        n = struct.unpack_from("<H", b, o)[0]
        o += 2
        if n:
            out[(block - 1) * 16 + i] = b[o:o + 2 * n].decode("utf-16le")
        o += 2 * n
    return out


def version(b):
    i = b.find(b"\xbd\x04\xef\xfe")
    if i < 0:
        return None
    ms, ls, pms, pls = struct.unpack_from("<IIII", b, i + 8)
    out = {"FileVersion#": "%d.%d.%d.%d" % (ms >> 16, ms & 0xFFFF, ls >> 16, ls & 0xFFFF)}
    for key in ("FileDescription", "FileVersion", "CompanyName", "InternalName", "OriginalFilename", "ProductVersion"):
        k = key.encode("utf-16le") + b"\0\0"
        j = b.find(k)
        if j >= 0:
            j = (j + len(k) + 3) & ~3
            v, _ = wstr(b, j)
            out[key] = v
    return out


def dbg_symbols(data):
    """COFF symbols from a separate .DBG (IMAGE_SEPARATE_DEBUG_HEADER, 'DI')."""
    if data[:2] != b"DI":
        return None
    nsec, exp, dbgsize = struct.unpack_from("<III", data, 0x18)
    o = 0x30 + 40 * nsec + exp
    names = []
    for k in range(dbgsize // 28):
        typ = struct.unpack_from("<I", data, o + 28 * k + 12)[0]
        sz, _, ptr = struct.unpack_from("<III", data, o + 28 * k + 16)
        if typ != 1:                # IMAGE_DEBUG_TYPE_COFF
            continue
        nsym, lsym = struct.unpack_from("<II", data, ptr)
        so = ptr + lsym
        strtab = so + 18 * nsym
        i = 0
        while i < nsym:
            raw = data[so + 18 * i: so + 18 * i + 18]
            nm, val, secn, typ2, cls, naux = struct.unpack("<8sIhHBB", raw)
            if nm[:4] == b"\0\0\0\0":
                off = struct.unpack_from("<I", nm, 4)[0]
                e = data.index(b"\0", strtab + off)
                name = data[strtab + off:e].decode("latin1")
            else:
                name = nm.rstrip(b"\0").decode("latin1")
            if cls == 2 and secn > 0:   # external
                names.append((name, "func" if (typ2 >> 4) == 2 else "data"))
            i += 1 + naux
        break
    return names


def survey(root):
    out = {}
    for dp, _, fs in os.walk(root):
        for f in fs:
            p = os.path.join(dp, f)
            rel = os.path.relpath(p, root)
            d = open(p, "rb").read()
            if f.lower().endswith(".scr"):
                pe = PE(d)
                res = pe.resources()
                info = {"machine": MACH.get(pe.machine, hex(pe.machine)), "timestamp": pe.ts, "linker": pe.linker,
                        "size": len(d), "sections": [s[0] for s in pe.sections],
                        "imports": {k: len(v) for k, v in pe.imports().items()},
                        "gl_imports": sorted(sum((v for k, v in pe.imports().items() if k.lower().startswith(("opengl", "glu", "d3d"))), [])),
                        "strings": {}, "dialogs": {}, "version": None, "res_types": sorted({str(k[0]) for k in res})}
                for (t, n, *_), b in res.items():
                    if t == 6:
                        info["strings"].update(strings(b, n))
                    elif t == 5:
                        info["dialogs"][str(n)] = dialog(b)
                    elif t == 16:
                        info["version"] = version(b)
                    elif t not in (3, 14, 24):
                        info.setdefault("other_res", []).append([str(t), str(n), len(b)])
                out[rel] = info
            elif f.lower().endswith(".dbg"):
                out[rel] = {"dbg_symbols": dbg_symbols(d)}
    return out


if __name__ == "__main__":
    json.dump(survey(sys.argv[1]), sys.stdout, indent=1, sort_keys=True, default=str)
