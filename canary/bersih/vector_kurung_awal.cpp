#include <vector>
int main() {
    std::vector<int> v{10, 20, 30};  // ukuran 3
    v[2] = 99;                       // 2 < 3 → aman
    return v[2];
}
