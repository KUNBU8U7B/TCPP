#include <cstdlib>
void* buat(std::size_t n);          // didefinisikan di berkas lain
int main() {
    void* p = buat(64);
    std::free(p);                   // dibebaskan → seimbang
    return 0;
}
