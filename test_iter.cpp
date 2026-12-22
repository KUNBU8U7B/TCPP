#include <vector>
int main() {
    std::vector<int> v = {1, 2, 3};
    auto it = v.begin();
    v.push_back(4);
    int x = *it;  // iterator tidak valid setelah push_back
    return 0;
}
