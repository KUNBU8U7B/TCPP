// canary rusak #8: array dikirim keluar lingkup — harus ditangkap raw-c-array
#include <cstdio>

void isi(char* tujuan) {   // penerima tidak tahu ukuran kotaknya
    (void)tujuan;
}

int main() {
    char nama[16];
    isi(nama);             // baris 10: array dikirim ke fungsi → PELANGGARAN
    std::printf("%s\n", nama);
    return 0;
}