#include <cstdio>
int main() {
    int x;
    std::printf("%zu\n", sizeof(x));   // sizeof TIDAK membaca nilai → aman
    return 0;
}
