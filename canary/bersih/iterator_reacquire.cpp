#include <vector>
int main() {
    std::vector<int> v = {1, 2, 3};
    auto it = v.begin();
    v.push_back(9);
    it = v.begin();   // iterator SAH lagi
    int x = *it;      // aman
    return x;
}