// canary bersih #7: union dibaca anggota yang sama dengan tulisan — 0 pelanggaran

union Pesan {
    int angka;
    float pecahan;
};

int main() {
    Pesan p;
    p.angka = 7;            // ditulis sebagai int
    return p.angka;         // dibaca sebagai int → aman
}