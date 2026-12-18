#include <vector>
class Daftar {
    int data_[8];
public:
    int& operator[](int i) { return data_[i]; }     // kelas sendiri, indeks lokal
    int operator[](int i) const { return data_[i]; }
};
int main() { Daftar d; d[0] = 1; d[7] = 2; return d[0]; }
