#include <utility>
#include <string>
std::string buat() { return "x"; }
int main() {
    std::string s = buat();
    std::string t = std::move(s);     // pindah, lalu s tidak dipakai lagi
    return (int)t.size();
}
