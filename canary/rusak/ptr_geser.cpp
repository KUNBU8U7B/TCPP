// canary rusak #18: pointer ke elemen digeser erase — harus ditangkap container-resize
#include <vector>

int main() {
    std::vector<int> v = {1, 2, 3, 4};
    int* p = &v[1];                   // pointer ke elemen
    v.erase(v.begin());               // elemen bergeser → p menggantung
    return *p;                        // baris 8: dipakai setelah penggeser → PELANGGARAN
}