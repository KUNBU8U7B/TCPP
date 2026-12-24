#include <vector>
void pakai(int);
int main() {
    std::vector<int> v = {1, 2, 3};
    int& r = v[0];
    v.push_back(4);
    pakai(r);   // bentuk argumen → referensi menggantung
    int z = r;  // bentuk baca nilai → referensi menggantung
    (void)z;
    return 0;
}