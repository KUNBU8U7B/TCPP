#include <utility>
#include <string>
int main() {
    std::string a = "satu";
    std::string b = std::move(a);
    a = std::string("dua");           // a diisi ulang → aman
    return (int)(a.size() + b.size());
}
