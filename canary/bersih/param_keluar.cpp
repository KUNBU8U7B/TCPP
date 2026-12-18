// canary: variabel diisi lewat parameter keluaran non-const reference
#include <cstdio>
struct Utf8 { unsigned cp; int n; };
bool utf8Buka(const char* s, int i, Utf8& out) { out.cp = (unsigned)s[i]; out.n = 1; return true; }
int main() {
    const char* s = "a";
    int i = 0;
    Utf8 cp;                     // tanpa nilai awal
    if (utf8Buka(s, i, cp, 0)) { // cp & 0 DIISI fungsi itu → aman
        std::printf("%u %d\n", cp.cp, cp.n);
    }
    return 0;
}
