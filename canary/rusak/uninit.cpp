// canary rusak #14: variabel dipakai sebelum diisi — harus ditangkap uninitialized-use
#include <cstdio>

int main() {
    int x;                      // belum diisi
    std::printf("%d\n", x);     // baris 6: dipakai sebelum diisi → PELANGGARAN
    return 0;
}