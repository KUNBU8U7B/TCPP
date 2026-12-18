#include <vector>
int main() {
    std::vector<int> v = {1, 2, 3};
    int total = 0;
    for (int& x : v) total += x;      // range-for: referensi tidak disimpan
    v.push_back(4);                   // boleh — x sudah tidak dipakai
    return total + v[3];
}
