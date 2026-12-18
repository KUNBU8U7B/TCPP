#include <string>
#include <cstdio>
int main() {
    std::string nama[3];             // array kelas aman (punya konstruktor)
    nama[0] = "budi";
    std::printf("%s\n", nama[0].c_str());
    return 0;
}
