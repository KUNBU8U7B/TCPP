#include <cstddef>
void salin(char* dst, std::size_t n);   // didefinisikan di berkas lain
int main() {
    char buf[16];
    std::size_t n = 16;
    salin(buf, n);                  // ukuran ikut → aman walau lintas-berkas
    return buf[0];
}
