// canary rusak #17: referensi ke elemen digeser push_back — harus ditangkap container-resize
#include <vector>

int main() {
    std::vector<int> v = {1, 2, 3};
    int& r = v[0];                    // referensi ke elemen pertama
    v.push_back(4);                   // bisa memindah memori → r menggantung
    return r;                         // baris 8: dipakai setelah penggeser → PELANGGARAN
}