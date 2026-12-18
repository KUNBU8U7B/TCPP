// canary bersih #5: pemakaian array lewat indeks, BUKAN deklarasi — 0 pelanggaran
// (menguji aturan raw-c-array tidak salah tuduh pada: return v[i], if (data[0]),
//  int x = data[1], for (int i = ...), dan pemakaian di dalam tanda kurung.)
#include <vector>
#include <cstdio>

int ambil(const std::vector<int>& v, int i) {
    return v[i];                       // indeks, bukan deklarasi
}

int main() {
    std::vector<int> data = {1, 2, 3};
    if (data[0] > 0) std::printf("ada\n");      // indeks
    int x = data[1];                            // indeks
    for (int i = 0; i < (int)data.size(); ++i) std::printf("%d ", data[i]);
    std::printf("\n%d %d\n", ambil(data, 0), x);
    return 0;
}