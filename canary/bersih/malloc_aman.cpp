// canary bersih #6: malloc/free seimbang, tidak dipakai setelah free — 0 pelanggaran
#include <cstdlib>

int main() {
    int* p = (int*)malloc(sizeof(int) * 4);
    p[0] = 7;
    free(p);
    return 0;
}