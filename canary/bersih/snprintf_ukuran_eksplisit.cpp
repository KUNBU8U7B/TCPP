#include <cstdio>
int main() {
    char buf[64];
    int n = 5;
    snprintf(buf, 64, "%d", n);      // ukuran dikirim EKSPLISIT → aman
    return 0;
}
