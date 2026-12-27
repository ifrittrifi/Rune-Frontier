#!/usr/bin/env python3
"""Merakit dua shader renderer GX langsung ke SPIR-V (tanpa glslang). Hasil: runtime/shaders.h

vertex  : in pos(vec4, loc 0), uv(vec2, loc 1), color(vec4, loc 2) -> gl_Position, uv, color
fragment (varian "frag_bayang" juga mengalikan warna dengan peta bayangan di set 1, koordinat uv2 loc 3): T = texture(tex, uv), R = color, hasil = k0 + k1*T + k2*R + k3*T*R (push constant, lihat tev.h); piksel dibuang bila alfanya < konstanta 0 (alpha test GX)
"""
import struct
from pathlib import Path


class Module:
    def __init__(self):
        self.n = 0
        self.caps, self.entry, self.modes, self.deco, self.types, self.code = [], [], [], [], [], []

    def id(self):
        self.n += 1
        return self.n

    @staticmethod
    def op(section, code, *args):
        section.append(((len(args) + 1) << 16) | code)
        section.extend(args)

    def t(self, code, *args):          # tipe: id hasil di operand pertama
        i = self.id()
        self.op(self.types, code, i, *args)
        return i

    def v(self, code, type_, *args):   # konstanta/variabel: tipe lalu id hasil
        i = self.id()
        self.op(self.types, code, type_, i, *args)
        return i

    def c(self, code, type_, *args):   # instruksi di dalam fungsi
        i = self.id()
        self.op(self.code, code, type_, i, *args)
        return i

    def words(self):
        head = [0x07230203, 0x00010000, 0, self.n + 1, 0]
        mm = [(3 << 16) | 14, 0, 1]    # OpMemoryModel Logical GLSL450
        return head + self.caps + mm + self.entry + self.modes + self.deco + self.types + self.code


def string(s):
    b = s.encode() + b"\0"
    b += b"\0" * (-len(b) % 4)
    return list(struct.unpack(f"<{len(b) // 4}I", b))


INPUT, UNIFORM_CONSTANT, OUTPUT = 1, 0, 3
LOCATION, BUILTIN, BINDING, SET = 30, 11, 33, 34


def build(stage):
    m = Module()
    m.op(m.caps, 17, 1)                # Capability Shader
    void = m.t(19)
    fnty = m.t(33, void)
    f32 = m.t(22, 32)
    v2 = m.t(23, f32, 2)
    v4 = m.t(23, f32, 4)

    def var(type_, storage, *deco):
        ptr = m.t(32, storage, type_)
        i = m.v(59, ptr, storage)
        m.op(m.deco, 71, i, *deco)
        return i

    main = m.id()
    if stage == "vert":
        pos = var(v4, INPUT, LOCATION, 0)
        uv = var(v2, INPUT, LOCATION, 1)
        col = var(v4, INPUT, LOCATION, 2)
        uv2 = var(v2, INPUT, LOCATION, 3)
        out_uv2 = var(v2, OUTPUT, LOCATION, 2)
        out_pos = var(v4, OUTPUT, BUILTIN, 0)
        out_uv = var(v2, OUTPUT, LOCATION, 0)
        out_col = var(v4, OUTPUT, LOCATION, 1)
        iface = [pos, uv, col, uv2, out_pos, out_uv, out_col, out_uv2]
    else:
        uv = var(v2, INPUT, LOCATION, 0)
        col = var(v4, INPUT, LOCATION, 1)
        out = var(v4, OUTPUT, LOCATION, 0)
        image = m.t(25, f32, 1, 0, 0, 0, 1, 0)   # 2D, sampled
        sampled = m.t(27, image)
        tex = var(sampled, UNIFORM_CONSTANT, BINDING, 0)
        m.op(m.deco, 71, tex, SET, 0)
        iface = [uv, col, out]
        if stage == "frag_bayang":
            uv2 = var(v2, INPUT, LOCATION, 2)
            peta = var(sampled, UNIFORM_CONSTANT, BINDING, 0)
            m.op(m.deco, 71, peta, SET, 1)
            satu = m.v(43, f32, 0x3F800000)
            iface += [uv2, peta]
        boolean = m.t(20)
        batas = m.v(50, f32, 0)                  # OpSpecConstant 0.0, SpecId 0
        m.op(m.deco, 71, batas, 1, 0)
        blok = m.t(30, v4, v4, v4, v4)           # push constant: struct { vec4 k0, k1, k2, k3 }
        m.op(m.deco, 71, blok, 2)                # Block
        for i in range(4):
            m.op(m.deco, 72, blok, i, 35, 16 * i)    # Offset
        ptr_blok = m.t(32, 9, blok)
        push = m.v(59, ptr_blok, 9)
        ptr_v4 = m.t(32, 9, v4)
        i32 = m.t(21, 32, 1)
        nomor = [m.v(43, i32, i) for i in range(4)]
    m.op(m.entry, 15, 0 if stage == "vert" else 4, main, *string("main"), *iface)
    if stage != "vert":
        m.op(m.modes, 16, main, 7)     # OriginUpperLeft
    m.op(m.code, 54, void, main, 0, fnty)
    m.op(m.code, 248, m.id())          # OpLabel
    load = lambda ty, src: m.c(61, ty, src)
    store = lambda dst, val: m.op(m.code, 62, dst, val)
    if stage == "vert":
        store(out_pos, load(v4, pos))
        store(out_uv, load(v2, uv))
        store(out_col, load(v4, col))
        store(out_uv2, load(v2, uv2))
    else:
        texel = m.c(87, v4, load(sampled, tex), load(v2, uv))   # ImageSampleImplicitLod
        warna = load(v4, col)
        k = [load(v4, m.c(65, ptr_v4, push, nomor[i])) for i in range(4)]
        tr = m.c(133, v4, texel, warna)                         # FMul
        hasil = m.c(129, v4, k[0], m.c(133, v4, k[1], texel))   # FAdd
        hasil = m.c(129, v4, hasil, m.c(133, v4, k[2], warna))
        hasil = m.c(129, v4, hasil, m.c(133, v4, k[3], tr))
        alfa = m.c(81, f32, hasil, 3)                           # CompositeExtract
        buang = m.c(184, boolean, alfa, batas)                  # FOrdLessThan
        kill, lanjut = m.id(), m.id()
        m.op(m.code, 247, lanjut, 0)                            # SelectionMerge
        m.op(m.code, 250, buang, kill, lanjut)
        m.op(m.code, 248, kill)
        m.op(m.code, 252)                                       # Kill
        m.op(m.code, 248, lanjut)
        if stage == "frag_bayang":   # warna x bayangan; alfa tetap, jadi bentuk helai rumput tidak berubah
            s4 = m.c(87, v4, load(sampled, peta), load(v2, uv2))
            s4 = m.c(82, v4, satu, s4, 3)
            hasil = m.c(133, v4, m.c(133, v4, m.c(133, v4, hasil, s4), s4), s4)
        store(out, hasil)
    m.op(m.code, 253)
    m.op(m.code, 56)
    return m.words()


out = ["// Dibuat oleh tools/gen_shaders.py; jangan diedit.", "#pragma once", "#include <stdint.h>"]
for stage in ("vert", "frag", "frag_bayang"):
    w = build(stage)
    out.append(f"static const uint32_t k_{stage}_spv[] = {{")
    out += ["    " + " ".join(f"0x{x:08X}," for x in w[i:i + 8]) for i in range(0, len(w), 8)]
    out.append("};")
(Path(__file__).resolve().parent.parent / "runtime/shaders.h").write_text("\n".join(out) + "\n")
