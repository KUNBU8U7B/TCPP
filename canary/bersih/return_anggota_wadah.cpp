// canary: mengembalikan anggota objek (milik wadah), bukan variabel lokal
#include <map>
#include <string>
using Peta = std::map<int, std::string>;
Peta sesiPeta();
const std::string* cari(Peta& peta, int id) {
    auto it = peta.find(id);
    return it == peta.end() ? nullptr : &it->second;  // milik map → aman
}
int main() { Peta p; return cari(p, 1) ? 1 : 0; }
