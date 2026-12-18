#include <cstdio>
int main() {
    int a[5];
    for (int i = 0; i < 5; ++i) a[i] = i * i;   // indeks dinamis, dalam batas
    int total = 0;
    for (int i = 0; i < 5; ++i) total += a[i];
    std::printf("%d\n", total);
    return 0;
}
