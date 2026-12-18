#include <vector>
std::vector<int>& daftar(std::vector<int>& v) { return v; }   // parameter pemanggil
int main() { std::vector<int> v(2); return daftar(v)[1]; }
