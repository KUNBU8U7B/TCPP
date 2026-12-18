struct Nilai { int i; double d; };
int main() {
    Nilai v;
    for (int k = 0; k < 3; ++k) {
        v.i = k;                      // tulis & baca anggota yang SAMA
        if (v.i > 1) return v.i;
    }
    return v.i;
}
