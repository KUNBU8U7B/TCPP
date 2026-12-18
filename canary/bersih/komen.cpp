// canary bersih #2: kata terlarang hanya muncul di komentar — 0 pelanggaran
// jangan pakai new atau delete sembarangan; strcpy juga berbahaya.
#include <cstdio>

/* reinterpret_cast tidak dipakai di berkas ini */
int main() {
    std::printf("new, delete, strcpy, reinterpret_cast hanya di komentar\n");
    return 0;
}