// canary rusak #19: objek dipakai setelah std::move — harus ditangkap use-after-move
#include <string>
#include <utility>

int main() {
    std::string a = "satu";
    std::string b = std::move(a);     // a dipindah
    return (int)(a.size() + b.size()); // baris 8: a dibaca padahal sudah dipindah → PELANGGARAN
}