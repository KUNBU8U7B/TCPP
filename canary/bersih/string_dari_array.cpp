#include <string>
int main() {
    char nama[32] = "budi";
    std::string s(nama);      // salinan aman (nama null-terminated)
    return (int)s.size();
}
