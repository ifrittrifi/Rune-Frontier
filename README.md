# Rune-Frontier

Eksperimen port Rune Factory Frontier (Wii, USA) ke Nintendo Switch lewat rekompilasi statis.
Status: game boot di Switch, membaca disc, dan menggambar. Belum sampai gameplay.

## Menjalankan (manual)

1. `main.dol` (dump disc milik sendiri) ada di root repo ini. Repo harus tetap **privat**.
2. Buka tab **Actions** → **Terjemahkan DOL** → **Run workflow**.
3. Unduh artifact **translate-log**.

Workflow hanya berjalan kalau dipicu manual.

## Rencana renderer

MesaBO2-Switch (Vulkan NVK) — https://github.com/ifrittrifi/MesaBO2-Switch

## Workflow build (manual)

- **full-build**: kompilasi semua dari nol, simpan cache objek.
- **no-cache-build**: pakai cache objek, hanya kompilasi yang berubah.

Hasil: `Rune-Frontier.nro` (uji boot), `librff_recomp.a`, `report.txt`, `link.log`.

## Menjalankan uji boot di Switch

1. Salin seluruh folder hasil ekstraksi disc ke dalam `Rune-Frontier/` dengan nama `game`. Isinya jangan diubah:

   ```
   sdmc:/switch/Rune-Frontier/
   ├── Rune-Frontier.nro
   └── game/
       ├── sys/     (main.dol, fst.bin, ...)
       ├── files/   (data game)
       └── ...
   ```
2. Buka hbmenu lewat title takeover (tahan R saat membuka game), bukan dari Album.
3. Tunggu 1-2 menit, tahan + dan - selama 1 detik untuk keluar, lalu ambil `sdmc:/switch/Rune-Frontier/Rune-Frontier.log`.

Kontrol: gamepad Switch dibaca game sebagai Classic Controller (A, B, X, Y, L, R, ZL, ZR, +, -, D-pad, dua stik).
Tombol HOME Wii tidak dipetakan. Gerakan dan pointer Wii Remote tidak ditiru.

Semua video (.thp) sementara dilewati karena pemutarnya belum jalan.

Warna layar: biru = guest berjalan, merah = guest berhenti, warna lain = sudah ada frame GX.

Pembagian kerja: CPU menjalankan kode game dan menyiapkan vertex serta tekstur (`runtime/gx.cpp`,
`runtime/gx_draw.inc`); GPU menggambar semua piksel dan menskalakan ke layar (`runtime/gpu.cpp`).
Shader dirakit oleh `tools/gen_shaders.py`. Uji renderer di PC: `sim/gputest.cpp`.

Batasan: belum ada audio dan Wii Remote; grafis belum mendukung TEV bertingkat, alpha test,
scissor, pencahayaan, kabut, dan tekstur hasil salinan EFB.
