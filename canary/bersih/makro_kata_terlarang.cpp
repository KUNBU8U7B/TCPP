// #define yang MEMUAT kata terlarang bukan pelanggaran — itu hanya teks makro
#define ALOKASI(T) new T
#define SALIN strcpy
#define BATAS 32
#include <cstdio>
int main() {
    int x = BATAS;                 // makro konstanta, bukan array
    std::printf("%d\n", x);
    return 0;
}
