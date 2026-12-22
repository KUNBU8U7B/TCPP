#include <vector>
int main() {
    std::vector<int> v = {1, 2, 3};
    int* p = &v[0];
    v.push_back(4);
    int x = p[0];  // pointer ke elemen tidak valid setelah push_back
    return 0;
}
