#include <vector>
std::vector<int>& ambil(std::vector<int>& v) { return v; }   // elemen bukan, wadah
int main() { std::vector<int> v(4); return ambil(v)[3]; }
