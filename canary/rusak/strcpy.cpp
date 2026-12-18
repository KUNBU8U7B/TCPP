// canary rusak #2: fungsi C berbahaya — harus ditangkap dangerous-c-functions
#include <cstring>
#include <cstdio>

int main() {
    char dst[8];
    const char* src = "teks yang panjang sekali untuk kotak kecil";
    strcpy(dst, src);             // baris 8: PELANGGARAN dangerous-c-functions
    std::printf("%s\n", dst);
    return 0;
}