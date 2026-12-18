// canary bersih #8: array C dipakai lokal dengan indeks dalam batas — 0 pelanggaran
// (membuktikan aturan TIDAK melarang array hanya karena ada)
#include <cstdio>

int main() {
    int nilai[3];
    nilai[0] = 10;         // indeks 0 < 3
    nilai[1] = 20;         // indeks 1 < 3
    nilai[2] = 30;         // indeks 2 < 3
    std::printf("%d\n", nilai[1]);
    return 0;
}