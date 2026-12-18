// canary rusak #5: array C — harus ditangkap raw-c-array
#include <cstdio>

int main() {
    char nama[16];                 // baris 5: PELANGGARAN raw-c-array
    int nilai[3] = {1, 2, 3};      // baris 6: PELANGGARAN raw-c-array
    std::printf("%s %d\n", nama, nilai[0]);
    return 0;
}