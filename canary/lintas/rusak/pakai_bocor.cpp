#include <cstdlib>
void* buat(std::size_t n);
int main() {
    void* p = buat(64);             // baris 4: tidak pernah dibebaskan → PELANGGARAN
    (void)p;
    return 0;
}
