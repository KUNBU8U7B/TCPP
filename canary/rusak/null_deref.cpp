// canary rusak #15: penunjuk null dipakai — harus ditangkap null-deref
#include <cstdio>

int main() {
    int* p = nullptr;
    *p = 5;                     // baris 6: dereference null → PELANGGARAN
    std::printf("%d\n", *p);
    return 0;
}