// canary rusak #13: pointer ke variabel lokal dikembalikan — harus ditangkap dangling-return
int* ambil() {
    int lokal = 7;
    return &lokal;              // baris 4: pointer ke lokal → PELANGGARAN
}
int main() { return *ambil(); }