// Layar lebar 16:9. Game punya mode 16:9 sendiri (pengaturan layar Wii): bila aktif ia menggambar adegan
// yang lebih lebar ke bingkai 640 piksel yang termampat, lalu bingkai itu dibentangkan penuh ke layar Switch.
// Berkas layar-43.txt di folder game mengembalikan tampilan 4:3 asli.
#pragma once
#include <unistd.h>
inline bool rff_layar_lebar() {
    static const bool lebar = access("sdmc:/switch/Rune-Frontier/layar-43.txt", F_OK) != 0;
    return lebar;
}
