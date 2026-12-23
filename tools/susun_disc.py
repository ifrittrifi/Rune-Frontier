# Susun ulang potongan data game menjadi file jarang (sparse) pada offset aslinya.
import os, sys
src, out = sys.argv[1], sys.argv[2]
for line in open(os.path.join(src, "daftar.txt")):
    seg, block, size, path = line.rstrip("\n").split(" ", 3)
    dst = os.path.normpath(os.path.join(out, path))
    assert dst.startswith(os.path.normpath(out) + os.sep)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    with open(dst, "r+b" if os.path.exists(dst) else "w+b") as f:
        f.truncate(int(size))
        f.seek(int(block) * 65536)
        f.write(open(os.path.join(src, seg), "rb").read())
