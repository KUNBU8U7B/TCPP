// canary rusak #4: malloc tanpa free — harus ditangkap c-malloc-free
#include <cstdlib>
#include <cstdio>

int main() {
    void* blok = malloc(64);      // baris 6: PELANGGARAN c-malloc-free
    std::printf("%p\n", blok);
    return 0;                      // free tidak pernah dipanggil → memori bocor
}