// canary rusak #10: memori dipakai setelah dibebaskan — harus ditangkap c-malloc-free
#include <cstdlib>
#include <cstdio>

int main() {
    int* p = (int*)malloc(sizeof(int) * 4);
    free(p);
    std::printf("%d\n", p[0]);   // baris 8: dipakai setelah free → PELANGGARAN
    return 0;
}