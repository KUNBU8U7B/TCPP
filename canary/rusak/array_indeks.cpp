// canary rusak #7: indeks melewati ukuran array — harus ditangkap raw-c-array
#include <cstdio>

int main() {
    int nilai[3];
    nilai[0] = 10;
    nilai[10] = 99;        // baris 7: indeks 10 melewati ukuran 3 → PELANGGARAN
    std::printf("%d\n", nilai[0]);
    return 0;
}