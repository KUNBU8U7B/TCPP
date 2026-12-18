// canary rusak #1: memori manual (new/delete) — harus ditangkap raw-new-delete
#include <cstdio>

int main() {
    int* angka = new int[4];      // baris 5: PELANGGARAN raw-new-delete
    angka[0] = 7;
    std::printf("%d\n", angka[0]);
    delete[] angka;               // baris 8: PELANGGARAN raw-new-delete
    return 0;
}