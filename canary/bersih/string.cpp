// canary bersih #3: kata terlarang muncul di dalam string/char — 0 pelanggaran
#include <cstdio>

int main() {
    const char* pesan = "strcpy dan sprintf adalah fungsi berbahaya";
    char kutip = '"';                       // karakter kutip, bukan awal string
    std::printf("%s (%c)\n", pesan, kutip);
    return 0;
}