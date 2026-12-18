// canary bersih #10: mengembalikan parameter/static, dan variabel sudah diisi — 0 pelanggaran
#include <cstdio>

int& ambil(int& p) { return p; }          // parameter: milik pemanggil → aman
int& statis() { static int x = 1; return x; }  // static hidup sepanjang program

int main() {
    int n = 10;
    int& r = ambil(n);
    int y = 0;                            // punya nilai awal
    y = y + 1;                            // dipakai setelah diisi
    std::printf("%d %d\n", r, statis() + y);
    return 0;
}