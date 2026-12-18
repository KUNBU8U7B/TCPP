#include <cstring>
struct Pesan { int a; int b; };
int main() {
    Pesan p{1, 2};
    Pesan q;
    memcpy(&q, &p, sizeof(Pesan));   // ukuran benar-benar benar → aman
    return q.a;
}
