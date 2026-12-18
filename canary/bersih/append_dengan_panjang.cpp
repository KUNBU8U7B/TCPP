// canary: array dikirim BERSAMA panjangnya di panggilan yang sama
#include <cstdio>
#include <string>
int main() {
    char buf[64];
    int r = 5;
    for (int i = 0; i < r; ++i) buf[i] = 'a';
    std::string s;
    s.append(buf, (size_t)r);      // panjang ikut → aman
    s.append(buf, 5);              // panjang literal → aman
    s.append(buf, r);              // ident mirip panjang → aman
    std::printf("%zu\n", s.size());
    return 0;
}
