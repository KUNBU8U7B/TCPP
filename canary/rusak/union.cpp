// canary rusak #6: union dibaca anggota yang tidak aktif — harus ditangkap union

union Pesan {
    int angka;
    float pecahan;
};

int main() {
    Pesan p;
    p.pecahan = 3.5f;      // baris 10: ditulis sebagai float
    return p.angka;        // baris 11: dibaca sebagai int → PELANGGARAN union
}