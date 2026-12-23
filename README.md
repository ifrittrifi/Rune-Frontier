# Rune-Frontier

Eksperimen port Rune Factory Frontier (Wii, USA) ke Nintendo Switch lewat rekompilasi statis.
Status: tahap 1 (menguji terjemahan `main.dol` ke C++). Belum menghasilkan `.nro`.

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

1. Salin `Rune-Frontier.nro` dan `main.dol` ke `sdmc:/switch/Rune-Frontier/`.
   Asset disc (folder `files` hasil ekstraksi) diganti nama menjadi `game` dan ditaruh di
   `sdmc:/switch/Rune-Frontier/game/`, dan `sys/fst.bin` di `sdmc:/switch/Rune-Frontier/fst.bin` (belum dibaca oleh uji boot).
2. Buka hbmenu lewat title takeover (tahan R saat membuka game), bukan dari Album.
3. Tunggu 1-2 menit, tekan + untuk keluar, lalu ambil `sdmc:/switch/Rune-Frontier/Rune-Frontier.log`.

Warna layar: biru = guest berjalan, merah = guest berhenti, warna lain = sudah ada frame GX.

Batasan: grafis baru tahap 1 (perintah GX dibaca, geometri belum digambar); belum ada disc, audio,
controller, interupsi, maupun thread game. `Rune-Frontier.map.gz` dipakai untuk membaca alamat crash.
Kode di `runtime/` di-link dengan sumber WiiCompiled (GPL-3.0).

Grafis tahap 2: rasterizer CPU (`runtime/gx_draw.inc`) yang hasilnya ditampilkan lewat MesaBO2.
