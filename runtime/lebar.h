// Layar lebar 16:9. Game punya mode 16:9 sendiri (pengaturan layar Wii): bila aktif ia menggambar adegan
// yang lebih lebar ke bingkai 640 piksel yang termampat, lalu bingkai itu dibentangkan penuh ke layar Switch.
// Berkas layar-43.txt di folder game mengembalikan tampilan 4:3 asli.
#pragma once
#include <unistd.h>
inline bool rff_layar_lebar() {
    static const bool lebar = access("sdmc:/switch/Rune-Frontier/layar-43.txt", F_OK) != 0;
    return lebar;
}

// Skala resolusi internal dari config.ini (baris "resolusi=N"): 1 = asli Wii (640x528), 2 = 1280x1056
// (bawaan), 3 = 1920x1584. Berkasnya dibuat otomatis bila belum ada.
#include <stdio.h>
inline int rff_resolusi() {
    static const int skala = [] {
        const char *path = "sdmc:/switch/Rune-Frontier/config.ini";
        int n = 2;
        if (FILE *f = fopen(path, "r")) {
            char baris[128];
            while (fgets(baris, sizeof baris, f)) sscanf(baris, " resolusi = %d", &n);
            fclose(f);
        } else if (FILE *w = fopen(path, "w")) {
            fputs("; resolusi: 1 = asli Wii (paling ringan), 2 = 2x (bawaan), 3 = 3x (paling tajam, paling berat)\nresolusi=2\n", w);
            fclose(w);
        }
        return n < 1 ? 1 : n > 3 ? 3 : n;
    }();
    return skala;
}

// Pencatat profil CPU. config.ini: tanpa baris "profil" = otomatis (hanya mencatat saat game melambat),
// profil=1 = selalu mencatat, profil=0 = mati.
inline int rff_profil() {
    int n = -1;
    if (FILE *f = fopen("sdmc:/switch/Rune-Frontier/config.ini", "r")) {
        char baris[128];
        while (fgets(baris, sizeof baris, f)) sscanf(baris, " profil = %d", &n);
        fclose(f);
    }
    return n;
}
