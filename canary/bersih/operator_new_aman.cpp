// canary bersih: operator new/operator delete yang sah (overload C++)
#include <cstdio>
#include <cstddef>

struct Alat {
    static void* operator new(std::size_t n) { return ::operator new(n); }
    static void operator delete(void* p) { ::operator delete(p); }
    static void operator delete(void* p, std::size_t) { ::operator delete(p); }
    int data[4];                      // array anggota, dipakai dengan indeks lokal
};

int main() {
    Alat a;
    a.data[0] = 1;                    // 0 < 4 → aman
    a.data[3] = 4;                    // 3 < 4 → aman
    std::printf("%d\n", a.data[0]);
    return 0;
}