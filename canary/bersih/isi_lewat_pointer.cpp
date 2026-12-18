#include <cstdio>
void isi(int* out) { *out = 7; }
int main() {
    int x;
    isi(&x);                          // alamat diambil, diisi oleh fungsi → aman
    std::printf("%d\n", x);
    return 0;
}
