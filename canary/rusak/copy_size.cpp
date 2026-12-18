// canary rusak #16: menyalin lebih besar dari ukuran tujuan — harus ditangkap copy-size
#include <cstring>

int main() {
    char dst[8];
    const char* src = "teks yang sangat panjang sekali";
    memcpy(dst, src, 32);           // baris 7: 32 > 8 → PELANGGARAN copy-size
    return dst[0];
}