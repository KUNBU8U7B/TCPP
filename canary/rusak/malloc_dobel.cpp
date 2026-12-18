// canary rusak #9: free ganda — harus ditangkap c-malloc-free
#include <cstdlib>

int main() {
    void* p = malloc(64);
    free(p);
    free(p);               // baris 7: dibebaskan dua kali → PELANGGARAN
    return 0;
}