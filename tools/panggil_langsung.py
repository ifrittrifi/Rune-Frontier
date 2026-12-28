#!/usr/bin/env python3
"""Ubah panggilan antarfungsi hasil terjemahan menjadi panggilan langsung.

Penerjemah menulis InvokeDirectCpu<alamat>(ctx): di build ini berarti mencari di daftar fungsi,
memanggil tak langsung, dan menyimpan 18 register pecahan pada SETIAP panggilan. Langkah akhir
penerjemah (emit-build-shards) yang merapikannya tidak dipakai, karena kita mengompilasi satu file
per fungsi supaya --wrap (hooks.inc) tetap jalan. Aturannya sama dengan LowerStableDirectCalls:
register hanya dijaga bila fungsi yang dipanggil memang mengubahnya (fpr_mask).
Pakai: panggil_langsung.py <dir_functions>
"""
import re
import sys
from pathlib import Path

DAFTAR = re.compile(r"// RECOMP_REGISTRATION base 0x([0-9A-Fa-f]{8}) (\w+) preserves=\w+ fpr_mask=0x([0-9A-Fa-f]+)")
PANGGIL = re.compile(r"\bInvokeDirectCpu<0x([0-9A-Fa-f]{8})u>\s*\(\s*(\w+)\s*\)")
UMUM = {0x8023BD38}   # alamat yang oleh runtime diberi perlakuan khusus (ApplyRuntimeCallOptions)


def main():
    berkas = sorted(Path(sys.argv[1]).rglob("*.cpp"))
    isi = {f: f.read_text() for f in berkas}
    fungsi = {}
    for teks in isi.values():
        for alamat, nama, mask in DAFTAR.findall(teks):
            fungsi[int(alamat, 16)] = (nama, int(mask, 16) & 0xFFFFC000)
    if not fungsi:
        sys.exit("panggil_langsung: tidak ada penanda RECOMP_REGISTRATION")
    langsung = terjaga = tetap = 0
    for f, teks in isi.items():
        sendiri = {int(a, 16) for a, _, _ in DAFTAR.findall(teks)}
        perlu = set()

        def ganti(m):
            nonlocal langsung, terjaga, tetap
            alamat, ctx = int(m[1], 16), m[2]
            info = fungsi.get(alamat)
            # fungsi di file ini sendiri dibiarkan: panggilan di dalam satu objek tidak kena --wrap
            if not info or info[0] != "func_%08X" % alamat or alamat in sendiri or alamat in UMUM:
                tetap += 1
                return m[0]
            nama, mask = info
            perlu.add(nama)
            if not mask:
                langsung += 1
                return f"{nama}({ctx})"
            terjaga += 1
            return f"do {{ PpcFixedNonvolatileFprGuard<0x{mask:08X}u> penjaga_fpr({ctx}); {nama}({ctx}); }} while (false)"

        baru = PANGGIL.sub(ganti, teks)
        if not perlu:
            continue
        akhir = list(re.finditer(r"^#include[^\n]*\n", baru, re.M))
        if not akhir:
            sys.exit(f"panggil_langsung: {f.name} tanpa #include")
        p = akhir[-1].end()
        dekl = "".join(f'extern "C" void {n}(CpuContext* ctx);\n' for n in sorted(perlu))
        f.write_text(baru[:p] + dekl + baru[p:])
    print(f"panggil_langsung: {langsung} langsung, {terjaga} langsung+jaga FPR, {tetap} tetap umum, {len(fungsi)} fungsi")
    if langsung + terjaga == 0:
        sys.exit("panggil_langsung: tidak ada yang diubah")


if __name__ == "__main__":
    main()
