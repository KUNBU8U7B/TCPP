#include <vector>
#include <cstdio>
int main() {
    std::vector<int> v = {1, 2, 3};
    const int& r = v.at(1);           // referensi ke elemen
    std::printf("%d\n", r);           // dipakai SEBELUM push_back → aman
    v.push_back(4);
    return v[3];
}
