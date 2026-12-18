// canary bersih #9: std::vector dipakai dalam batas atau lewat .at() — 0 pelanggaran
#include <vector>

int main() {
    std::vector<int> v(3);
    v[0] = 1;                   // 0 < 3
    v[2] = 3;                   // 2 < 3
    int y = v.at(1);            // .at() diperiksa saat jalan
    std::vector<int> w = {4, 5, 6};
    return v[0] + w[2] + y;     // indeks dalam batas
}