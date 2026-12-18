#include <cstdlib>
#include <cstdio>
void bersih(void* p) { std::free(p); }
int main() {
    void* blok = std::malloc(64);
    std::printf("%p\n", blok);
    bersih(blok);                    // free oleh helper, nama beda → saat ini curiga bocor?
    return 0;
}
