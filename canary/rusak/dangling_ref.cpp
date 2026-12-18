// canary rusak #12: referensi ke variabel lokal dikembalikan — harus ditangkap dangling-return
int& ambil() {
    int lokal = 42;
    return lokal;               // baris 4: referensi ke lokal → PELANGGARAN
}
int main() { return ambil(); }