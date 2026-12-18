// canary rusak #3: reinterpret_cast — harus ditangkap reinterpret-cast
#include <cstdio>

int main() {
    float nilai = 1.5f;

    int* bit = reinterpret_cast<int*>(&nilai);   // baris 7: PELANGGARAN reinterpret-cast
    std::printf("%d\n", *bit);
    return 0;
}