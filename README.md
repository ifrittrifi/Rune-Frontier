# Rune-Frontier

Eksperimen port Rune Factory Frontier (Wii, USA) ke Nintendo Switch lewat rekompilasi statis.
Status: tahap 1 (menguji terjemahan `main.dol` ke C++). Belum menghasilkan `.nro`.

## Menjalankan (manual)

1. Unggah `main.dol` dari disc milik sendiri ke root repo ini. Repo harus tetap **privat**.
2. Buka tab **Actions** → **Terjemahkan DOL** → **Run workflow**.
3. Unduh artifact **translate-log**.

Workflow hanya berjalan kalau dipicu manual.

## Rencana renderer

MesaBO2-Switch (Vulkan NVK) — https://github.com/ifrittrifi/MesaBO2-Switch
