// canary rusak #11: indeks melewati ukuran std::vector — harus ditangkap vector-bounds
#include <vector>

int main() {
    std::vector<int> v(3);      // ukuran 3
    v[0] = 1;
    v[10] = 99;                 // baris 7: indeks 10 melewati ukuran 3 → PELANGGARAN
    return v[0];
}