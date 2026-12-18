// canary: anggota bernama sama dengan variabel, diakses lewat penunjuk
#include <deque>
struct Antrian {
    std::deque<int> q;
    void kerja(Antrian* q) { q->q.pop_front(); }   // anggota 'q' lewat penunjuk 'q' → aman
    void kontainer() { q.clear(); }
};
int main() { Antrian a; a.kontainer(); return 0; }
