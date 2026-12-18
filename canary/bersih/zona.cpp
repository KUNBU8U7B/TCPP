// canary bersih #4: reinterpret_cast di dalam zona unsafe beralasan — 0 pelanggaran
#include <cstdio>

int main() {
    float nilai = 2.5f;

    TCPP_UNSAFE_BEGIN("kontrak biner vendor: bit float harus dibaca mentah")
    int* bit = reinterpret_cast<int*>(&nilai);
    std::printf("%d\n", *bit);
    TCPP_UNSAFE_END

    return 0;
}